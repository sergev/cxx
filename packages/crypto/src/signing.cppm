// Signing with a secret key.
export module crypto:signing;

import core;
import :secret;
import :hash;
import :exchange;

export namespace crypto {

// A signature with ECDSA: a sequence of two numbers in DER.
class Signature {
public:
    Span<const u8> bytes() const { return {bytes_, size_}; }

private:
    friend class SigningKey;
    u8 bytes_[2 + 2 * (2 + 1 + 48)] = {};
    usize size_ = 0;
};

// A key for signing with ECDSA. Who knows it can pretend to be its owner.
class SigningKey {
public:
    // Only with p256 and p384. Nothing if the secret number has the wrong size or value.
    static core::Option<SigningKey> from_secret(Group group, Span<const u8> secret);

    Group group() const { return pair_.group(); }
    // An uncompressed point, as `verify_ecdsa` needs it.
    Span<const u8> public_key() const { return pair_.public_key(); }

    // Signs the hash of a message, which was made with this kind. Panics if its size is wrong.
    //
    // ECDSA needs a new secret number each time. If it is used twice, or somebody can guess a part
    // of it, the key is lost. So it is made from the key and the hash (RFC 6979), and not by
    // chance. The same message always gets the same signature.
    Signature sign(HashKind kind, const Digest& digest) const;

private:
    SigningKey(const KeyPair& pair, Span<const u8> secret) : pair_(pair), secret_(secret) {}

    KeyPair pair_;  // has the same form as a key for an exchange, but is never used for one
    Secret<48> secret_;
};

}  // namespace crypto
