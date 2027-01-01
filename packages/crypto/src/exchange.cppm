// Agreeing on a secret with someone else, while everybody can listen.
export module crypto:exchange;

import core;
import :secret;

export namespace crypto {

enum class Group : u8 {
    x25519,  // RFC 7748; the fastest
    p256,    // NIST SP 800-56A, also called secp256r1
    p384,
};

// A random number that is secret, and what the other side needs to know. Use each one only once.
class KeyPair {
public:
    static KeyPair create(Group group);
    // With a known number, for tests. Nothing if it has the wrong size or value.
    static core::Option<KeyPair> from_secret(Group group, Span<const u8> secret);

    Group group() const { return group_; }
    // What to send: 32 bytes, or for the other groups 65 or 97 with an uncompressed point.
    Span<const u8> public_key() const { return {public_key_, public_size_}; }

    using Shared = Secret<48>;
    // The secret of both sides, made from what the other side has sent. It is not evenly
    // distributed, so make keys from it with a function such as `hkdf_extract`. Nothing if the other
    // side does not follow the rules.
    core::Option<Shared> agree(Span<const u8> public_key) const;

private:
    KeyPair() = default;

    Group group_ = Group::x25519;
    Secret<48> secret_;
    u8 public_key_[97] = {};
    usize public_size_ = 0;
};

}  // namespace crypto
