// Agreeing on a secret with someone else, while everybody can listen.
export module crypto:exchange;

import core;
import :secret;

export namespace crypto {

enum class Group : u8 {
    x25519,  // RFC 7748; the fastest
    p256,    // NIST SP 800-56A, also called secp256r1
    p384,
    // X25519 together with ML-KEM-768 (FIPS 203). Somebody who keeps the messages until there are
    // large quantum computers needs to break both. Here the second side needs a KeyAnswer: what it
    // sends is not a public key of the same kind.
    x25519_mlkem768,
};

constexpr Str name(Group group) {
    switch (group) {
    case Group::x25519: return "X25519";
    case Group::p256: return "P-256";
    case Group::p384: return "P-384";
    case Group::x25519_mlkem768: return "X25519MLKEM768";
    }
    return "";
}

// A random number that is secret, and what the other side needs to know. Use each one only once.
class KeyPair {
public:
    static KeyPair create(Group group);
    // With a known number, for tests. Nothing if it has the wrong size or value.
    static core::Option<KeyPair> from_secret(Group group, Span<const u8> secret);

    Group group() const { return group_; }
    // What to send: 32 bytes for X25519, 65 or 97 with an uncompressed point for P-256 and P-384,
    // and 1216 for X25519MLKEM768.
    Span<const u8> public_key() const { return {public_key_, public_size_}; }

    using Shared = Secret<64>;
    // The secret of both sides, made from what the other side has sent. It is not evenly
    // distributed, so make keys from it with a function such as `hkdf_extract`. Nothing if the other
    // side does not follow the rules. With ML-KEM, it can also be a secret that nobody else has.
    core::Option<Shared> agree(Span<const u8> public_key) const;

private:
    KeyPair() = default;

    Group group_ = Group::x25519;
    Secret<96> secret_;
    u8 public_key_[1216] = {};
    usize public_size_ = 0;
};

// The second side of an exchange: it has got a public key, and answers it. Works for all groups, and
// each time with new random numbers.
class KeyAnswer {
public:
    // Nothing if the other side does not follow the rules.
    static core::Option<KeyAnswer> create(Group group, Span<const u8> public_key);

    // What to send: a public key, or 1120 bytes for X25519MLKEM768.
    Span<const u8> public_key() const { return {public_key_, public_size_}; }
    // The same as `KeyPair::agree` returns on the other side.
    const KeyPair::Shared& shared() const { return shared_; }

private:
    KeyAnswer() = default;

    KeyPair::Shared shared_;
    u8 public_key_[1120] = {};
    usize public_size_ = 0;
};

}  // namespace crypto
