// Checking who has signed something. All functions return false for everything that is wrong: the
// signature, the key, or a size.
export module crypto:signature;

import core;
import :hash;
import :exchange;

export namespace crypto {

// RSA keys have from 2048 to 8192 bits. Shorter ones are not safe any more.
struct RsaKey {
    Span<const u8> modulus;   // with the highest byte first
    Span<const u8> exponent;  // at most 8 bytes, without zeros at the start
};

// The form of PKCS #1 v1.5.
[[nodiscard]] bool verify_rsa_pkcs1(const RsaKey& key, HashKind kind, const Digest& digest,
                                    Span<const u8> signature);
// The form PSS, where the random part is as long as the hash.
[[nodiscard]] bool verify_rsa_pss(const RsaKey& key, HashKind kind, const Digest& digest,
                                  Span<const u8> signature);

// ECDSA with p256 or p384. The key is an uncompressed point, and the signature a sequence of two
// numbers in DER. The digest can be of any kind.
[[nodiscard]] bool verify_ecdsa(Group group, Span<const u8> key, const Digest& digest,
                                Span<const u8> signature);

}  // namespace crypto
