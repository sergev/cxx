// What both versions have in common. After ssl_client.c, ssl_tls13_client.c, ssl_tls12_client.c and
// ssl_tls.c of Mbed TLS.
module tls;

import core;
import collections;
import crypto;
import sys;
import text;
import x509;

static constexpr usize largest_message = usize(1) << 17;  // mostly for certificates
static constexpr usize most_certificates = 16;

// The random number of a request to start again (RFC 8446, section 4.1.3)
static constexpr u8 retry_random[32] = {0xcf, 0x21, 0xad, 0x74, 0xe5, 0x9a, 0x61, 0x11,
                                        0xbe, 0x1d, 0x8c, 0x02, 0x1e, 0x65, 0xb8, 0x91,
                                        0xc2, 0xa2, 0x11, 0x16, 0x7a, 0xbb, 0x8c, 0x5e,
                                        0x07, 0x9e, 0x09, 0xe2, 0xc8, 0xa8, 0x33, 0x9c};

// Messages

tls::Result<void> Messages::add(const Record& record) {
    if (record.type != Content::handshake)
        return records_.fail(Alert::unexpected_message, "the server sends something unexpected");
    if (used_ == data_.size()) {
        data_.clear();
        used_ = 0;
    }
    data_.append(record.data);
    return {};
}

tls::Result<Option<Messages::Received>> Messages::take() {
    const auto rest = Span<const u8>(data_).slice_from(used_);
    if (rest.size() < 4)
        return Option<Received>();
    const usize size = 4 + (usize(rest[1]) << 16 | usize(rest[2]) << 8 | rest[3]);
    if (size > largest_message)
        return records_.fail(Alert::illegal_parameter, "a message of the server is too long");
    if (rest.size() < size)
        return Option<Received>();
    used_ += size;
    return Option<Received>(
        Received{static_cast<Message>(rest[0]), rest.slice(4, size), rest.slice(0, size)});
}

tls::Result<Messages::Received> Messages::next() {
    for (;;) {
        auto message = take();
        if (!message)
            return message.error();
        if (*message)
            return **message;
        auto record = records_.read();
        if (!record)
            return record.error();
        if (!*record)
            return tls::Error(tls::ErrorKind::refused, "the server has ended the connection");
        if (auto r = add(**record); !r)
            return r.error();
    }
}

// Handshake

void Handshake::add_to_transcript(Span<const u8> message) {
    if (hasher_)
        hasher_->add(message);
    else
        first_messages_.append(message);
}

void Handshake::start_transcript(crypto::HashKind hash) {
    hasher_.emplace(hash);
    hasher_->add(first_messages_);
}

tls::Result<void> Handshake::send(const Output& message) {
    add_to_transcript(message.data());
    return records_.write(Content::handshake, message.data());
}

tls::Result<Messages::Received> Handshake::expect(Message type) {
    auto message = messages_.next();
    if (message && message->type != type)
        return records_.fail(Alert::unexpected_message, "the server sends something unexpected");
    return message;
}

const crypto::KeyPair* Handshake::find_key(crypto::Group group) const {
    for (const auto& key : key_pairs_)
        if (key.group() == group)
            return &key;
    return nullptr;
}

// ClientHello: what we support, and our half of the key for TLS 1.3.
tls::Result<void> Handshake::send_hello() {
    auto hello = Output::message(Message::client_hello, [&](Output& out) {
        out.u16_(version_12);  // the real ones are in an extension
        out.bytes(client_random_);
        // Only to look like TLS 1.2, which some devices in between need.
        out.block(1, [&] { out.bytes(session_); });
        out.block(2, [&] {
            const bool aes_first = crypto::has_aes_instructions();
            for (bool is_first : {true, false})
                for (const Suite& suite : suites)
                    if ((suite.cipher != crypto::CipherKind::chacha20_poly1305) ==
                        (aes_first == is_first))
                        out.u16_(suite.number);
        });
        out.block(1, [&] { out.u8_(0); });  // no compression
        out.block(2, [&] {
            if (sends_name())
                out.extension(Extension::server_name, [&] {
                    Str host = target_.host;
                    if (text::ends_with(host, "."))
                        host = host.slice(0, host.size() - 1);
                    out.block(2, [&] {
                        out.u8_(0);
                        out.block(2, [&] { out.bytes(core::bytes_of(host)); });
                    });
                });
            out.extension(Extension::supported_versions, [&] {
                out.block(1, [&] { out.u16_(version_13).u16_(version_12); });
            });
            out.extension(Extension::supported_groups, [&] {
                out.block(2, [&] {
                    for (const NamedGroup& group : groups)
                        out.u16_(group.number);
                });
            });
            out.extension(Extension::signature_algorithms, [&] {
                out.block(2, [&] {
                    for (const SignatureScheme& scheme : schemes)
                        out.u16_(scheme.number);
                });
            });
            out.extension(Extension::key_share, [&] {
                out.block(2, [&] {
                    for (const NamedGroup& group : groups)
                        if (const auto* key = find_key(group.group)) {
                            out.u16_(group.number);
                            out.block(2, [&] { out.bytes(key->public_key()); });
                        }
                });
            });
            if (!cookie_.is_empty())
                out.extension(Extension::cookie,
                              [&] { out.block(2, [&] { out.bytes(cookie_); }); });
            if (!target_.protocols.is_empty())
                out.extension(Extension::protocols, [&] {
                    out.block(2, [&] {
                        for (Str protocol : target_.protocols)
                            out.block(1, [&] { out.bytes(core::bytes_of(protocol)); });
                    });
                });
            // Only for TLS 1.2
            out.extension(Extension::extended_master_secret, [] {});
            out.extension(Extension::renegotiation_info, [&] { out.u8_(0); });
            out.extension(Extension::point_formats, [&] { out.block(1, [&] { out.u8_(0); }); });
        });
    });
    return send(hello);
}

// ServerHello, or the request to start again, which has the same form.
tls::Result<Handshake::ServerHello> Handshake::parse_server_hello(Span<const u8> body) {
    Input input(body);
    const u16 version = input.u16_();
    const auto random = input.bytes(32);
    const auto session = input.block(1);
    const u16 suite = input.u16_();
    const u8 compression = input.u8_();
    Input extensions(input.is_empty() ? Span<const u8>() : input.block(2));
    if (!input.is_complete())
        return bad_message();
    // TLS 1.3 also has this number here. Mbed TLS once took 0x0304 for TLS 1.3 in one place and for
    // 1.2 in another, and ended up without a key (CVE-2026-115490).
    if (version != version_12)
        return records_.fail(Alert::protocol_version, "the server has neither TLS 1.2 nor 1.3");
    __builtin_memcpy(server_random_, random.data(), 32);

    ServerHello hello;
    hello.is_retry = random == Span<const u8>(retry_random);
    u32 seen = 0;
    Option<Extension> only_12, only_13;
    while (!extensions.is_empty()) {
        const Extension type = static_cast<Extension>(extensions.u16_());
        Input data(extensions.block(2));
        if (!extensions.is_good())
            return bad_message();
        int index;
        switch (type) {
        case Extension::supported_versions:
            index = 0;
            hello.is_13 = true;
            if (data.u16_() != version_13 || !data.is_complete())
                return illegal("the server has chosen a version that was not offered");
            break;
        case Extension::key_share:
            index = 1;
            only_13 = type;
            hello.key_share = data.all();
            break;
        case Extension::cookie:
            index = 2;
            only_13 = type;
            hello.cookie = data.block(2);
            if (!data.is_complete() || hello.cookie->is_empty() || !hello.is_retry)
                return illegal("the server has sent a wrong cookie");
            break;
        case Extension::protocols:
            index = 3;
            only_12 = type;
            hello.protocol = data.all();
            break;
        case Extension::extended_master_secret:
            index = 4;
            only_12 = type;
            hello.is_extended = true;
            if (!data.is_empty())
                return bad_message();
            break;
        case Extension::renegotiation_info:
            index = 5;
            only_12 = type;
            if (data.u8_() != 0 || !data.is_complete())
                return records_.fail(Alert::handshake_failure,
                                     "the server continues a connection that does not exist");
            break;
        case Extension::point_formats:
            index = 6;
            only_12 = type;
            break;
        case Extension::server_name:
            index = 7;
            only_12 = type;
            if (auto r = check_name_answer(data.all()); !r)
                return r.error();
            break;
        case Extension::supported_groups:
            index = 8;  // means nothing here, but some servers send it
            only_12 = type;
            break;
        default:
            return records_.fail(Alert::unsupported_extension,
                                 "the server answers something that was not asked");
        }
        if (seen & 1u << index)
            return illegal("the server has sent an extension twice");
        seen |= 1u << index;
    }
    if (hello.is_13 ? bool(only_12) : bool(only_13))
        return illegal("the server mixes TLS 1.2 and 1.3");
    if (!hello.is_13) {
        if (hello.is_retry || was_retried_)
            return illegal("the server has changed the version");
        // A server with TLS 1.3 says so here if it uses an older version. Since we have 1.3 too,
        // somebody has changed our message.
        const auto mark = random.slice(24, 31);
        if (mark == core::bytes_of("DOWNGRD") && random[31] <= 1)
            return illegal("somebody tries to force an older version of TLS");
    } else if (session != Span<const u8>(session_)) {
        return illegal("the server answers another message");
    }
    hello.suite = find_number(suites, suite);
    if (!hello.suite || hello.suite->is_13 != hello.is_13)
        return illegal("the server has chosen a cipher that was not offered");
    if (was_retried_ && hello.suite != outcome_.suite)
        return illegal("the server has changed the cipher");
    if (compression != 0)
        return illegal("the server wants compression");
    return hello;
}

// The server says that it has used the name. There is nothing in it.
tls::Result<void> Handshake::check_name_answer(Span<const u8> data) {
    if (!sends_name())
        return records_.fail(Alert::unsupported_extension,
                             "the server answers something that was not asked");
    if (!data.is_empty())
        return bad_message();
    return {};
}

tls::Result<void> Handshake::read_protocol(Span<const u8> data) {
    Input input(data);
    Input list(input.block(2));
    const auto name = list.block(1);
    if (!input.is_complete() || !list.is_complete() || name.is_empty())
        return bad_message();
    for (Str protocol : target_.protocols)
        if (core::bytes_of(protocol) == name) {
            outcome_.protocol = String(protocol);
            return {};
        }
    return illegal("the server has chosen a protocol that was not offered");
}

tls::Error Handshake::refuse(x509::Error error) {
    switch (error.kind) {
    case x509::ErrorKind::expired:
    case x509::ErrorKind::not_yet_valid: return records_.fail(Alert::certificate_expired, error);
    case x509::ErrorKind::unknown_issuer: return records_.fail(Alert::unknown_ca, error);
    case x509::ErrorKind::unsupported:
    case x509::ErrorKind::weak: return records_.fail(Alert::unsupported_certificate, error);
    default: return records_.fail(Alert::bad_certificate, error);
    }
}

// Reads the list of certificates, and decides whether the server is the right one.
tls::Result<void> Handshake::read_certificates(Input& list, bool has_extensions) {
    bool is_first = true;
    usize count = 0;
    while (!list.is_empty()) {
        const auto data = list.block(3);
        if (has_extensions) {
            // We have not asked for any, so there must not be any.
            if (!list.block(2).is_empty())
                return records_.fail(Alert::unsupported_extension,
                                     "the server answers something that was not asked");
        }
        if (!list.is_good() || data.is_empty())
            return bad_message();
        if (++count > most_certificates)
            return refuse(x509::ErrorKind::too_complex);
        auto certificate = x509::Certificate::parse(data);
        if (certificate)
            certificates_.push(*core::move(certificate));
        else if (is_first)
            return refuse(certificate.error());
        // Otherwise it cannot help, but perhaps it is not needed.
        is_first = false;
    }
    if (certificates_.is_empty())
        return bad_message();
    if (auto r = x509::verify_server(certificates_, target_.roots, target_.host, target_.now); !r)
        return refuse(r.error());
    return {};
}

// Checks a signature with the key of the server's certificate.
bool Handshake::verify(const SignatureScheme& scheme, Span<const u8> data,
                       Span<const u8> signature) const {
    const x509::PublicKey& key = certificates_[0].key();
    const Digest digest = crypto::hash(scheme.hash, data);
    switch (scheme.kind) {
    case SignatureScheme::Kind::ecdsa:
        if (key.kind != x509::KeyKind::p256 && key.kind != x509::KeyKind::p384)
            return false;
        return crypto::verify_ecdsa(
            key.kind == x509::KeyKind::p256 ? crypto::Group::p256 : crypto::Group::p384, key.point,
            digest, signature);
    case SignatureScheme::Kind::pss:
        return key.kind == x509::KeyKind::rsa &&
               crypto::verify_rsa_pss(key.rsa, scheme.hash, digest, signature);
    case SignatureScheme::Kind::pkcs1:
        return key.kind == x509::KeyKind::rsa &&
               crypto::verify_rsa_pkcs1(key.rsa, scheme.hash, digest, signature);
    }
    return false;
}

tls::Result<Outcome> Handshake::run() {
    if (target_.host.size() > 255)
        return tls::Error(x509::ErrorKind::wrong_name);  // no name is so long
    sys::random_bytes(client_random_);
    sys::random_bytes(session_);
    for (const NamedGroup& group : groups)
        if (group.is_first)
            key_pairs_.push(crypto::KeyPair::create(group.group));
    if (auto r = send_hello(); !r)
        return r.error();
    for (;;) {
        auto message = expect(Message::server_hello);
        if (!message)
            return message.error();
        auto hello = parse_server_hello(message->body);
        if (!hello)
            return hello.error();
        outcome_.suite = hello->suite;
        // After both, TLS 1.3 needs new keys or an answer from us.
        if (hello->is_13 && messages_.has_rest())
            return records_.fail(Alert::unexpected_message, "a message where the key changes");
        if (hello->is_retry) {
            if (auto r = retry(*hello, *message); !r)
                return r.error();
            continue;
        }
        if (!hasher_)
            start_transcript(hello->suite->hash);
        add_to_transcript(message->whole);
        auto result = hello->is_13 ? run_13(*hello) : run_12(*hello);
        if (!result)
            return result.error();
        return core::move(outcome_);
    }
}
