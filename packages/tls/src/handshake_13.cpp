// TLS 1.3 (RFC 8446). After ssl_tls13_client.c and ssl_tls13_generic.c of Mbed TLS.
module tls;

import core;
import collections;
import crypto;
import x509;

// The server wants another group for the key, or something else in our first message.
tls::Result<void> Handshake::retry(const ServerHello& hello, const Received& message) {
    if (was_retried_)
        return records_.fail(Alert::unexpected_message, "the server wants to start again twice");
    if (!hello.key_share && !hello.cookie)
        return illegal("the server wants to start again without a change");
    if (hello.key_share) {
        Input input(*hello.key_share);
        const NamedGroup* group = find_number(groups, input.u16_());
        if (!input.is_complete())
            return bad_message();
        if (!group || find_key(group->group))
            return illegal("the server wants to start again with a wrong group");
        key_pairs_.clear();
        key_pairs_.push(crypto::KeyPair::create(group->group));
    }
    if (hello.cookie)
        cookie_.append(*hello.cookie);

    // From now on, a message with its hash stands for the first message.
    const crypto::HashKind hash = hello.suite->hash;
    const Digest first = crypto::hash(hash, first_messages_);
    first_messages_.clear();
    start_transcript(hash);
    add_to_transcript(Output::message(Message::message_hash, [&](Output& out) {
                          out.bytes(first.bytes());
                      }).data());
    add_to_transcript(message.whole);

    was_retried_ = true;
    const u8 change[] = {1};
    if (auto r = records_.write(Content::change_cipher_spec, change); !r)
        return r;
    return send_hello();
}

tls::Result<void> Handshake::run_13(const ServerHello& hello) {
    const Suite& suite = *hello.suite;
    const crypto::HashKind hash = suite.hash;
    auto secret_of = [&](const Digest& secret, Str label) {
        return derive(hash, secret, label, transcript().bytes());
    };

    // The key
    if (!hello.key_share)
        return records_.fail(Alert::missing_extension, "the server has sent no key");
    Input share(*hello.key_share);
    const NamedGroup* group = find_number(groups, share.u16_());
    const auto server_key = share.block(2);
    if (!share.is_complete())
        return bad_message();
    const auto* key = group ? find_key(group->group) : nullptr;
    if (!key)
        return illegal("the server has sent a key of another group");
    outcome_.group = group->group;
    const auto shared = key->agree(server_key);
    if (!shared)
        return illegal("the server has sent a wrong key");
    const Digest handshake_secret =
        next_secret(hash, next_secret(hash, {}, {}), shared->bytes());
    const Digest client_secret = secret_of(handshake_secret, "c hs traffic");
    const Digest server_secret = secret_of(handshake_secret, "s hs traffic");
    records_.reading.start_13(suite, server_secret);
    // From here on, an alert must be encrypted too.
    if (!was_retried_) {
        const u8 change[] = {1};
        if (auto r = records_.write(Content::change_cipher_spec, change); !r)
            return r;
    }
    records_.writing.start_13(suite, client_secret);

    // EncryptedExtensions: the rest of the answers.
    auto message = expect(Message::encrypted_extensions);
    if (!message)
        return message.error();
    {
        Input input(message->body);
        Input extensions(input.block(2));
        if (!input.is_complete())
            return bad_message();
        bool has_name = false, has_groups = false, has_protocol = false;
        while (!extensions.is_empty()) {
            const Extension type = static_cast<Extension>(extensions.u16_());
            const auto data = extensions.block(2);
            if (!extensions.is_good())
                return bad_message();
            bool* seen = type == Extension::server_name        ? &has_name
                         : type == Extension::supported_groups ? &has_groups
                         : type == Extension::protocols        ? &has_protocol
                                                               : nullptr;
            if (!seen || (seen == &has_protocol && target_.protocols.is_empty()))
                return records_.fail(Alert::unsupported_extension,
                                     "the server answers something that was not asked");
            if (core::exchange(*seen, true))
                return illegal("the server has sent an extension twice");
            if (seen == &has_name)
                if (auto r = check_name_answer(data); !r)
                    return r;
            if (seen == &has_protocol)
                if (auto r = read_protocol(data); !r)
                    return r;
        }
    }
    add_to_transcript(message->whole);

    // CertificateRequest: only if the server wants to know who we are.
    message = messages_.next();
    if (!message)
        return message.error();
    const bool wants_certificate = message->type == Message::certificate_request;
    if (wants_certificate) {
        Input input(message->body);
        const auto context = input.block(1);
        input.block(2);
        if (!input.is_complete() || !context.is_empty())
            return bad_message();
        add_to_transcript(message->whole);
        message = messages_.next();
        if (!message)
            return message.error();
    }

    // Certificate: who the server claims to be.
    if (message->type != Message::certificate)
        return records_.fail(Alert::unexpected_message, "the server sends no certificate");
    {
        Input input(message->body);
        const auto context = input.block(1);
        Input list(input.block(3));
        if (!input.is_complete() || !context.is_empty())
            return bad_message();
        if (auto r = read_certificates(list, true); !r)
            return r;
    }
    add_to_transcript(message->whole);

    // CertificateVerify: it has the key for this certificate. The signature covers everything so far.
    const Digest until_certificate = transcript();
    message = expect(Message::certificate_verify);
    if (!message)
        return message.error();
    {
        Input input(message->body);
        const SignatureScheme* scheme = find_number(schemes, input.u16_());
        const auto signature = input.block(2);
        if (!input.is_complete())
            return bad_message();
        // Here, each scheme for ECDSA belongs to one curve, and PKCS #1 v1.5 is not allowed.
        if (!scheme || scheme->kind == SignatureScheme::Kind::pkcs1 ||
            (scheme->kind == SignatureScheme::Kind::ecdsa &&
             (certificates_[0].key().kind == x509::KeyKind::p256) !=
                 (scheme->hash == crypto::HashKind::sha256)))
            return illegal("the server has signed in a way that was not offered");
        Output content;
        for (int i = 0; i < 64; i++)
            content.u8_(0x20);
        content.bytes(core::bytes_of("TLS 1.3, server CertificateVerify"));
        content.u8_(0).bytes(until_certificate.bytes());
        if (!verify(*scheme, content.data(), signature))
            return records_.fail(Alert::decrypt_error,
                                 tls::Error(tls::ErrorKind::certificate,
                                            "the server does not have the key of its certificate"));
    }
    add_to_transcript(message->whole);

    // Finished: nobody has changed anything.
    const Digest expected = finished_13(hash, server_secret, transcript());
    message = expect(Message::finished);
    if (!message)
        return message.error();
    if (!crypto::is_same_secret(message->body, expected.bytes()))
        return records_.fail(Alert::decrypt_error, "somebody has changed the handshake");
    add_to_transcript(message->whole);
    if (messages_.has_rest())
        return records_.fail(Alert::unexpected_message, "a message where the key changes");

    const Digest main_secret = next_secret(hash, handshake_secret, {});
    const Digest client_main = secret_of(main_secret, "c ap traffic");
    const Digest server_main = secret_of(main_secret, "s ap traffic");

    // Our answer
    if (wants_certificate) {
        auto nothing = Output::message(Message::certificate, [](Output& out) {
            out.u8_(0);
            out.number(0, 3);
        });
        if (auto r = send(nothing); !r)
            return r;
    }
    const Digest own = finished_13(hash, client_secret, transcript());
    if (auto r = send(Output::message(Message::finished,
                                      [&](Output& out) { out.bytes(own.bytes()); }));
        !r)
        return r;
    records_.writing.start_13(suite, client_main);
    records_.reading.start_13(suite, server_main);
    records_.ignores_change = false;
    return {};
}
