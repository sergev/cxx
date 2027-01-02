// Nothing here is exported. What a client does to agree on keys, and to find out who the server is.
export module tls:handshake;

import core;
import collections;
import crypto;
import sys;
import text;
import time;
import x509;
import :error;
import :wire;
import :keys;
import :record;

using text::String;

struct Target {
    Str host;
    const x509::Roots& roots;
    Span<const Str> protocols;
    time::Timestamp now;
};

// Takes the messages of a handshake out of records. They can be divided in any way.
class Messages {
public:
    Messages(Records& records, usize limit) : records_(records), limit_(limit) {}

    struct Received {
        Message type;
        Span<const u8> body;
        Span<const u8> whole;  // with the type and the size; valid until the next one
    };
    tls::Result<Received> next();
    // Adds a record that was read by someone else.
    tls::Result<void> add(const Record& record);
    // The next message, if there is a complete one.
    tls::Result<Option<Received>> take();
    // Whether there is a part of another message. It would be wrong where the key changes: somebody
    // could have put it there before the encryption began.
    bool has_rest() const { return used_ < data_.size(); }

private:
    Records& records_;
    usize limit_;  // for one message
    Vec<u8> data_;
    usize used_ = 0;
};

// Everything that the connection needs later.
struct Outcome {
    const Suite* suite = nullptr;
    crypto::Group group = crypto::Group::x25519;
    String protocol;
};

class Handshake {
public:
    Handshake(Records& records, Messages& messages, const Target& target)
        : records_(records), messages_(messages), target_(target) {}
    tls::Result<Outcome> run();

private:
    using Received = Messages::Received;

    // Both versions
    tls::Result<void> send_hello();
    tls::Result<void> send(const Output& message);
    tls::Result<Received> expect(Message type);
    void add_to_transcript(Span<const u8> message);
    void start_transcript(crypto::HashKind hash);
    Digest transcript() const { return hasher_->finish(); }
    tls::Result<void> read_server_hello(const Received& message);
    // An address is not a name, so the server gets none (RFC 6066, section 3).
    bool sends_name() const { return !sys::parse_address(target_.host); }
    tls::Result<void> check_name_answer(Span<const u8> data);
    tls::Result<void> read_protocol(Span<const u8> data);
    tls::Result<void> read_certificates(Input& list, bool has_extensions);
    tls::Error refuse(x509::Error error);
    // Our key for a group, or null if the server has got none.
    const crypto::KeyPair* find_key(crypto::Group group) const;
    bool verify(const SignatureScheme& scheme, Span<const u8> data, Span<const u8> signature) const;
    tls::Error bad_message() {
        return records_.fail(Alert::decode_error, "a message of the server has a wrong form");
    }
    tls::Error illegal(Str text) { return records_.fail(Alert::illegal_parameter, text); }

    // What the server has chosen. Everything in it was offered, and nothing is there twice.
    struct ServerHello {
        bool is_13 = false, is_retry = false, is_extended = false;
        const Suite* suite = nullptr;
        Option<Span<const u8>> key_share{}, cookie{}, protocol{};
    };
    tls::Result<ServerHello> parse_server_hello(Span<const u8> body);

    // TLS 1.3
    tls::Result<void> retry(const ServerHello& hello, const Received& message);
    tls::Result<void> run_13(const ServerHello& hello);
    // TLS 1.2
    tls::Result<void> run_12(const ServerHello& hello);

    Records& records_;
    Messages& messages_;
    const Target& target_;
    Outcome outcome_;
    Vec<u8> first_messages_;  // before the kind of hash is known
    Option<crypto::Hasher> hasher_;
    Vec<crypto::KeyPair> key_pairs_;  // for different groups
    Vec<u8> cookie_;
    Vec<x509::Certificate> certificates_;
    u8 client_random_[32], server_random_[32], session_[32];
    bool was_retried_ = false;
};
