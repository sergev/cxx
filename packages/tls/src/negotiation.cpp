// The structure is that of handshake.cpp. Mbed TLS has the same in ssl_tls13_server.c.
module tls;

import core;
import collections;
import crypto;
import sys;
import text;
import x509;

namespace tls {

static bool contains_number(Span<const u8> list, u16 number) {
    for (usize i = 0; i + 1 < list.size(); i += 2)
        if ((list[i] << 8 | list[i + 1]) == number)
            return true;
    return false;
}

// A list of numbers with 2 bytes each, which must not be empty.
static Option<Span<const u8>> take_numbers(Input& data, usize size_of_size) {
    const auto list = data.block(size_of_size);
    if (!data.is_complete() || list.is_empty() || list.size() % 2 != 0)
        return core::none;
    return list;
}

Result<void> Negotiation::parse_extension(ClientHello& hello, Extension type, Input data) {
    switch (type) {
    case Extension::server_name: {
        Input list(data.block(2));
        const u8 kind = list.u8_();
        const auto name = list.block(2);
        // There is only one kind of name, and only one name of each kind.
        if (!data.is_complete() || !list.is_complete() || kind != 0 || name.is_empty())
            return bad_message();
        for (u8 c : name)
            if (c <= ' ' || c > '~')
                return illegal("the name of the server is not valid");
        hello.name = Str(reinterpret_cast<const char*>(name.data()), name.size());
        return {};
    }
    case Extension::supported_versions:
        hello.versions = take_numbers(data, 1);
        return hello.versions ? Result<void>() : bad_message();
    case Extension::supported_groups:
        hello.groups = take_numbers(data, 2);
        return hello.groups ? Result<void>() : bad_message();
    case Extension::signature_algorithms:
        hello.schemes = take_numbers(data, 2);
        return hello.schemes ? Result<void>() : bad_message();
    case Extension::protocols: {
        const auto all = data.block(2);
        Input list(all);
        if (!data.is_complete() || all.is_empty())
            return bad_message();
        while (!list.is_empty())
            if (list.block(1).is_empty())  // also if it is cut
                return bad_message();
        hello.protocols = all;
        return {};
    }
    case Extension::key_share: {
        Input list(data.block(2));
        if (!data.is_complete())
            return bad_message();
        hello.has_key_shares = true;  // the list can be empty: then the client waits for our choice
        while (!list.is_empty()) {
            const u16 number = list.u16_();
            const auto key = list.block(2);
            if (!list.is_good() || key.is_empty())
                return bad_message();
            if (const NamedGroup* group = find_number(groups, number)) {
                auto& place = hello.keys[group - groups];
                if (place)
                    return illegal("the client has sent two keys of the same group");
                place = key;
            }
        }
        return {};
    }
    case Extension::early_data:
        hello.has_early_data = true;
        return {};
    default: return {};  // there are always some that we do not know
    }
}

Result<Negotiation::ClientHello> Negotiation::parse_hello(Span<const u8> body) {
    ClientHello hello;
    Input input(body);
    const u16 version = input.u16_();
    input.bytes(32);  // random; only the hash of the message needs it
    hello.session = input.block(1);
    hello.suites = input.block(2);
    const auto compressions = input.block(1);
    Input extensions(input.is_empty() ? Span<const u8>() : input.block(2));
    if (!input.is_complete() || hello.session.size() > 32 || hello.suites.is_empty() ||
        hello.suites.size() % 2 != 0 || compressions.is_empty())
        return bad_message();

    u8 seen[65536 / 8] = {};
    Extension last{};
    while (!extensions.is_empty()) {
        const u16 number = extensions.u16_();
        const auto data = extensions.block(2);
        if (!extensions.is_good())
            return bad_message();
        if (seen[number / 8] & 1 << number % 8)
            return illegal("the client has sent an extension twice");
        seen[number / 8] |= static_cast<u8>(1 << number % 8);
        last = static_cast<Extension>(number);
        if (auto r = parse_extension(hello, last, Input(data)); !r)
            return r.error();
    }

    if (version != version_12 || !hello.versions || !contains_number(*hello.versions, version_13))
        return records_.fail(Alert::protocol_version, "the client does not have TLS 1.3");
    if (compressions.size() != 1 || compressions[0] != 0)
        return illegal("the client wants compression");
    constexpr u16 psk = static_cast<u16>(Extension::pre_shared_key);
    if (seen[psk / 8] & 1 << psk % 8 && last != Extension::pre_shared_key)
        return illegal("the client has put its extensions into a wrong order");
    if (!hello.groups || !hello.has_key_shares || !hello.schemes)
        return records_.fail(Alert::missing_extension, "the client has left out an extension");
    for (const NamedGroup& group : groups)
        if (hello.keys[&group - groups] && !contains_number(*hello.groups, group.number))
            return illegal("the client has sent a key of a group that it does not support");
    return hello;
}

// The client knows best which cipher is fast for it, and we have all of them.
Result<void> Negotiation::choose_suite(const ClientHello& hello) {
    for (usize i = 0; i < hello.suites.size(); i += 2) {
        const Suite* suite =
            find_number(suites, static_cast<u16>(hello.suites[i] << 8 | hello.suites[i + 1]));
        if (!suite || !suite->is_13)
            continue;
        if (outcome_.suite && outcome_.suite != suite)
            return illegal("the client has changed its ciphers");
        outcome_.suite = suite;
        return {};
    }
    return nothing_common("the client has no common cipher");
}

Result<void> Negotiation::choose_protocol(const ClientHello& hello) {
    if (!hello.protocols || options_.protocols.is_empty())
        return {};
    for (Str protocol : options_.protocols) {
        Input list(*hello.protocols);
        while (!list.is_empty())
            if (list.block(1) == core::bytes_of(protocol)) {
                outcome_.protocol = String(protocol);
                return {};
            }
    }
    return records_.fail(Alert::no_application_protocol, "the client has no common protocol");
}

static u16 scheme_of(const crypto::SigningKey& key) {
    return key.group() == crypto::Group::p256 ? 0x0403 : 0x0503;
}

Result<void> Negotiation::choose_identity(const ClientHello& hello) {
    identity_ = nullptr;
    for (const Identity* identity : identities_) {
        if (!contains_number(*hello.schemes, scheme_of(identity->key_)))
            continue;
        const bool fits = !hello.name.is_empty() && x509::is_for_host(identity->first_, hello.name);
        if (fits || !identity_) {
            identity_ = identity;
            has_used_name_ = fits;
        }
        if (fits)
            break;
    }
    if (!identity_)
        return nothing_common("the client cannot check our kind of certificate");
    return {};
}

Result<const NamedGroup*> Negotiation::choose_group(const ClientHello& hello) {
    if (demanded_) {
        // The client may change nothing else, and must send exactly this key.
        for (const NamedGroup& group : groups)
            if (bool(hello.keys[&group - groups]) != (&group == demanded_))
                return illegal("the client has not sent the key that we need");
        return demanded_;
    }
    for (const NamedGroup& group : groups)
        if (hello.keys[&group - groups])
            return &group;
    for (const NamedGroup& group : groups)
        if (contains_number(*hello.groups, group.number)) {
            demanded_ = &group;
            return static_cast<const NamedGroup*>(nullptr);
        }
    return nothing_common("the client has no common group for the key");
}

// Only to look like TLS 1.2, which some devices in between need.
Result<void> Negotiation::send_change() {
    const u8 change[] = {1};
    return records_.write(Content::change_cipher_spec, change);
}

// ServerHello. Without a key it is the request to start again with another group.
Result<void> Negotiation::send_hello(const ClientHello& hello, const NamedGroup& group,
                                     Option<Span<const u8>> key) {
    u8 random[32];
    if (key)
        sys::random_bytes(random);
    else
        __builtin_memcpy(random, retry_random, 32);
    auto message = Output::message(Message::server_hello, [&](Output& out) {
        out.u16_(version_12);  // the real one is in an extension
        out.bytes(random);
        out.block(1, [&] { out.bytes(hello.session); });
        out.u16_(outcome_.suite->number);
        out.u8_(0);
        out.block(2, [&] {
            out.extension(Extension::supported_versions, [&] { out.u16_(version_13); });
            out.extension(Extension::key_share, [&] {
                out.u16_(group.number);
                if (key)
                    out.block(2, [&] { out.bytes(*key); });
            });
        });
    });
    hasher_->add(message.data());
    return records_.write(Content::handshake, message.data());
}

// The client has sent no key that we can use.
Result<void> Negotiation::ask_again(const ClientHello& hello, Span<const u8> message) {
    const crypto::HashKind hash = outcome_.suite->hash;
    // From now on, a message with its hash stands for the first message.
    const Digest first = crypto::hash(hash, message);
    hasher_.emplace(hash);
    hasher_->add(Output::message(Message::message_hash, [&](Output& out) {
                     out.bytes(first.bytes());
                 }).data());
    if (auto r = send_hello(hello, *demanded_, core::none); !r)
        return r;
    return hello.session.is_empty() ? Result<void>() : send_change();
}

void Negotiation::add_to_flight(const Output& message) {
    hasher_->add(message.data());
    flight_.append(message.data());
}

Result<Outcome> Negotiation::run() {
    for (;;) {
        auto message = messages_.next();
        if (!message)
            return message.error();
        if (message->type != Message::client_hello)
            return records_.fail(Alert::unexpected_message, "the client sends something unexpected");
        // After this, we have an answer, or new keys.
        if (messages_.has_rest())
            return records_.fail(Alert::unexpected_message, "a message where the key changes");
        auto hello = parse_hello(message->body);
        if (!hello)
            return hello.error();
        if (auto r = choose_suite(*hello); !r)
            return r.error();
        if (auto r = choose_identity(*hello); !r)
            return r.error();
        if (auto r = choose_protocol(*hello); !r)
            return r.error();
        const bool was_asked_again = demanded_ != nullptr;
        auto group = choose_group(*hello);
        if (!group)
            return group.error();
        if (hello->has_early_data) {
            if (was_asked_again)
                return illegal("the client sends early data again");
            records_.expect_early_data();
        }
        if (!*group) {
            if (auto r = ask_again(*hello, message->whole); !r)
                return r.error();
            continue;
        }

        // The keys for the rest of the handshake
        const auto answer =
            crypto::KeyAnswer::create((*group)->group, *hello->keys[*group - groups]);
        if (!answer)
            return illegal("the client has sent a wrong key");
        outcome_.group = (*group)->group;
        const Suite& suite = *outcome_.suite;
        const crypto::HashKind hash = suite.hash;
        if (!hasher_)
            hasher_.emplace(hash);
        hasher_->add(message->whole);
        if (auto r = send_hello(*hello, **group, answer->public_key()); !r)
            return r.error();
        if (!was_asked_again && !hello->session.is_empty())
            if (auto r = send_change(); !r)
                return r.error();
        auto secret_of = [&](const Digest& secret, Str label) {
            return derive(hash, secret, label, transcript().bytes());
        };
        const Digest handshake_secret =
            next_secret(hash, next_secret(hash, {}, {}), answer->shared().bytes());
        const Digest client_secret = secret_of(handshake_secret, "c hs traffic");
        const Digest server_secret = secret_of(handshake_secret, "s hs traffic");
        records_.writing.start_13(suite, server_secret);
        records_.reading.start_13(suite, client_secret);

        // EncryptedExtensions, Certificate
        add_to_flight(Output::message(Message::encrypted_extensions, [&](Output& out) {
            out.block(2, [&] {
                if (has_used_name_)
                    out.extension(Extension::server_name, [] {});
                if (!outcome_.protocol.is_empty())
                    out.extension(Extension::protocols, [&] {
                        out.block(2, [&] {
                            out.block(1, [&] { out.bytes(core::bytes_of(outcome_.protocol)); });
                        });
                    });
            });
        }));
        add_to_flight(Output::message(Message::certificate, [&](Output& out) {
            out.u8_(0);
            out.block(3, [&] {
                for (const Vec<u8>& certificate : identity_->chain_) {
                    out.block(3, [&] { out.bytes(certificate); });
                    out.u16_(0);
                }
            });
        }));

        // CertificateVerify: we have the key for this certificate. The signature covers everything
        // so far, so it cannot be used for another connection.
        const crypto::SigningKey& key = identity_->key_;
        const crypto::HashKind signed_hash = key.group() == crypto::Group::p256
                                                 ? crypto::HashKind::sha256
                                                 : crypto::HashKind::sha384;
        Output content;
        for (int i = 0; i < 64; i++)
            content.u8_(0x20);
        content.bytes(core::bytes_of("TLS 1.3, server CertificateVerify"));
        content.u8_(0).bytes(transcript().bytes());
        const auto signature = key.sign(signed_hash, crypto::hash(signed_hash, content.data()));
        add_to_flight(Output::message(Message::certificate_verify, [&](Output& out) {
            out.u16_(scheme_of(key));
            out.block(2, [&] { out.bytes(signature.bytes()); });
        }));

        // Finished
        const Digest own = finished_13(hash, server_secret, transcript());
        add_to_flight(Output::message(Message::finished,
                                      [&](Output& out) { out.bytes(own.bytes()); }));
        if (auto r = records_.write(Content::handshake, flight_); !r)
            return r.error();
        const Digest main_secret = next_secret(hash, handshake_secret, {});
        const Digest client_main = secret_of(main_secret, "c ap traffic");
        const Digest server_main = secret_of(main_secret, "s ap traffic");
        records_.writing.start_13(suite, server_main);

        // The answer: nobody has changed anything.
        const Digest expected = finished_13(hash, client_secret, transcript());
        message = messages_.next();
        if (!message)
            return message.error();
        if (message->type != Message::finished)
            return records_.fail(Alert::unexpected_message, "the client sends something unexpected");
        if (!crypto::is_same_secret(message->body, expected.bytes()))
            return records_.fail(Alert::decrypt_error, "somebody has changed the handshake");
        if (messages_.has_rest())
            return records_.fail(Alert::unexpected_message, "a message where the key changes");
        records_.reading.start_13(suite, client_main);
        records_.ignores_change = false;
        return core::move(outcome_);
    }
}

}  // namespace tls
