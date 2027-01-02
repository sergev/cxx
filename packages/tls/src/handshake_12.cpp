// TLS 1.2 (RFC 5246, RFC 8422), with an exchange of keys for each connection. After ssl_tls12_client.c
// and ssl_tls.c of Mbed TLS.
module tls;

import core;
import collections;
import crypto;
import x509;

tls::Result<void> Handshake::run_12(const ServerHello& hello) {
    const Suite& suite = *hello.suite;
    records_.ignores_change = false;
    if (hello.protocol) {
        if (target_.protocols.is_empty())
            return records_.fail(Alert::unsupported_extension,
                                 "the server answers something that was not asked");
        if (auto r = read_protocol(*hello.protocol); !r)
            return r;
    }

    // Certificate: who the server claims to be.
    auto message = expect(Message::certificate);
    if (!message)
        return message.error();
    {
        Input input(message->body);
        Input list(input.block(3));
        if (!input.is_complete())
            return bad_message();
        if (auto r = read_certificates(list, false); !r)
            return r;
        if ((certificates_[0].key().kind == x509::KeyKind::rsa) != suite.is_rsa)
            return illegal("the certificate does not fit the cipher");
    }
    add_to_transcript(message->whole);

    // ServerKeyExchange: the key of the server, signed with the key of its certificate.
    message = expect(Message::server_key_exchange);
    if (!message)
        return message.error();
    {
        Input input(message->body);
        const u8 kind = input.u8_();
        const NamedGroup* group = find_number(groups, input.u16_());
        const auto server_key = input.block(1);
        const SignatureScheme* scheme = find_number(schemes, input.u16_());
        const auto signature = input.block(2);
        if (!input.is_complete())
            return bad_message();
        if (kind != 3 || !group || group->is_only_13)
            return illegal("the server has chosen a group that was not offered");
        if (!scheme)
            return illegal("the server has signed in a way that was not offered");
        Output content;
        content.bytes(client_random_).bytes(server_random_);
        content.bytes(message->body.slice(0, 4 + server_key.size()));
        if (!verify(*scheme, content.data(), signature))
            return records_.fail(Alert::decrypt_error,
                                 tls::Error(tls::ErrorKind::certificate,
                                            "the server does not have the key of its certificate"));
        if (!find_key(group->group))
            key_pairs_.push(crypto::KeyPair::create(group->group));
        outcome_.group = group->group;
        cookie_.clear();
        cookie_.append(server_key);
    }
    const crypto::KeyPair& key = *find_key(outcome_.group);
    const auto shared = key.agree(cookie_);
    if (!shared)
        return illegal("the server has sent a wrong key");
    add_to_transcript(message->whole);

    // CertificateRequest: only if the server wants to know who we are. Then ServerHelloDone.
    message = messages_.next();
    if (!message)
        return message.error();
    const bool wants_certificate = message->type == Message::certificate_request;
    if (wants_certificate) {
        add_to_transcript(message->whole);
        message = messages_.next();
        if (!message)
            return message.error();
    }
    if (message->type != Message::server_hello_done)
        return records_.fail(Alert::unexpected_message, "the server sends something unexpected");
    if (!message->body.is_empty())
        return bad_message();
    add_to_transcript(message->whole);

    // Our answer
    if (wants_certificate)
        if (auto r = send(Output::message(Message::certificate,
                                          [](Output& out) { out.number(0, 3); }));
            !r)
            return r;
    if (auto r = send(Output::message(Message::client_key_exchange,
                                      [&](Output& out) {
                                          out.block(1, [&] { out.bytes(key.public_key()); });
                                      }));
        !r)
        return r;

    // The keys
    crypto::Secret<48> main;
    if (hello.is_extended)  // RFC 7627
        crypto::tls12_expand(suite.hash, shared->bytes(), "extended master secret",
                             transcript().bytes(), {}, main.resize(48));
    else
        crypto::tls12_expand(suite.hash, shared->bytes(), "master secret", client_random_,
                             server_random_, main.resize(48));
    const usize key_size = crypto::key_size(suite.cipher);
    const usize iv_size = suite.cipher == crypto::CipherKind::chacha20_poly1305 ? 12 : 4;
    crypto::Secret<2 * (32 + 12)> keys;
    crypto::tls12_expand(suite.hash, main.bytes(), "key expansion", server_random_, client_random_,
                         keys.resize(2 * (key_size + iv_size)));
    Input parts(keys.bytes());
    const auto client_key = parts.bytes(key_size), server_key = parts.bytes(key_size);
    const auto client_iv = parts.bytes(iv_size), server_iv = parts.bytes(iv_size);
    auto finished = [&](Str label, Span<u8> result) {
        crypto::tls12_expand(suite.hash, main.bytes(), label, transcript().bytes(), {}, result);
    };

    const u8 change[] = {1};
    if (auto r = records_.write(Content::change_cipher_spec, change); !r)
        return r;
    records_.writing.start_12(suite, client_key, client_iv);
    u8 own[12], expected[12];
    finished("client finished", own);
    if (auto r = send(Output::message(Message::finished, [&](Output& out) { out.bytes(own); })); !r)
        return r;

    // The same from the server. A change of the key at any other place is an error.
    finished("server finished", expected);
    auto record = records_.read();
    if (!record)
        return record.error();
    if (!*record || (*record)->type != Content::change_cipher_spec || messages_.has_rest() ||
        (*record)->data.size() != 1 || (*record)->data[0] != 1)
        return records_.fail(Alert::unexpected_message, "the server does not use the key");
    records_.reading.start_12(suite, server_key, server_iv);
    message = expect(Message::finished);
    if (!message)
        return message.error();
    if (!crypto::is_same_secret(message->body, expected))
        return records_.fail(Alert::decrypt_error, "somebody has changed the handshake");
    if (messages_.has_rest())
        return records_.fail(Alert::unexpected_message, "the server sends something unexpected");
    return {};
}
