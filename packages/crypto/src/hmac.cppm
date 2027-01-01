// Checksums with a key, and keys made from other keys.
export module crypto:hmac;

import core;
import :secret;
import :hash;

export namespace crypto {

// HMAC (RFC 2104): a checksum that only those who know the key can make.
class Hmac {
public:
    Hmac(HashKind kind, Span<const u8> key);

    Hmac& add(Span<const u8> data) {
        inner_.add(data);
        return *this;
    }
    Hmac& add(Str text) { return add(core::bytes_of(text)); }
    // The checksum of everything that was added. This object can be used further.
    Digest finish() const;

private:
    Hasher inner_, outer_;
};

// HKDF (RFC 5869): makes one good key from a secret, and then any number of keys from that one.
Digest hkdf_extract(HashKind kind, Span<const u8> salt, Span<const u8> secret);
// Fills `output`, which can have up to 255 times the size of a hash. Panics if it is larger.
void hkdf_expand(HashKind kind, Span<const u8> key, Span<const u8> info, Span<u8> output);

// The same for TLS 1.2 (RFC 5246, section 5), which has its own way. The seed can have two parts.
void tls12_expand(HashKind kind, Span<const u8> secret, Str label, Span<const u8> seed1,
                  Span<const u8> seed2, Span<u8> output);

}  // namespace crypto
