// Nothing here is exported. What a server does to agree on keys (RFC 8446). Only TLS 1.3.
export module tls:negotiation;

import core;
import collections;
import crypto;
import text;
import :error;
import :wire;
import :keys;
import :record;
import :handshake;
import :identity;
import :server;

constexpr usize group_count = sizeof groups / sizeof groups[0];

namespace tls {

class Negotiation {
public:
    Negotiation(Records& records, Messages& messages, Span<const Identity* const> identities,
                const ServerOptions& options)
        : records_(records), messages_(messages), identities_(identities), options_(options) {}
    Result<Outcome> run();

private:
    using Received = Messages::Received;

    // What the client has offered. Everything points into its message.
    struct ClientHello {
        Span<const u8> session{}, suites{};
        Str name{};
        bool has_early_data = false, has_key_shares = false;
        Option<Span<const u8>> versions{}, groups{}, schemes{}, protocols{};
        // For each of our groups
        Option<Span<const u8>> keys[group_count]{};
    };
    Result<ClientHello> parse_hello(Span<const u8> body);
    Result<void> parse_extension(ClientHello& hello, Extension type, Input data);
    // What we use. Each fails if there is nothing in common.
    Result<void> choose_suite(const ClientHello& hello);
    Result<void> choose_protocol(const ClientHello& hello);
    Result<void> choose_identity(const ClientHello& hello);
    // Null if the client must first send a key.
    Result<const NamedGroup*> choose_group(const ClientHello& hello);

    Result<void> send_hello(const ClientHello& hello, const NamedGroup& group,
                            Option<Span<const u8>> key);
    Result<void> send_change();
    Result<void> ask_again(const ClientHello& hello, Span<const u8> message);
    void add_to_flight(const Output& message);
    Digest transcript() const { return hasher_->finish(); }
    Error bad_message() {
        return records_.fail(Alert::decode_error, "a message of the client has a wrong form");
    }
    Error illegal(Str text) { return records_.fail(Alert::illegal_parameter, text); }
    Error nothing_common(Str text) { return records_.fail(Alert::handshake_failure, text); }

    Records& records_;
    Messages& messages_;
    Span<const Identity* const> identities_;
    const ServerOptions& options_;
    Outcome outcome_;
    const Identity* identity_ = nullptr;
    bool has_used_name_ = false;
    Option<crypto::Hasher> hasher_;
    // After we have asked for another key, this is the only group that can be used.
    const NamedGroup* demanded_ = nullptr;
    Vec<u8> flight_;  // messages that are sent together
};

}  // namespace tls
