// Encryption that also notices every change of the data (AEAD).
export module crypto:cipher;

import core;
import :secret;
import :engine;

export namespace crypto {

enum class CipherKind : u8 {
    aes_128_gcm,        // NIST SP 800-38D
    aes_256_gcm,
    chacha20_poly1305,  // RFC 8439; the fastest without `has_aes_instructions`
};

constexpr Str name(CipherKind kind) {
    switch (kind) {
    case CipherKind::aes_128_gcm: return "AES-128-GCM";
    case CipherKind::aes_256_gcm: return "AES-256-GCM";
    case CipherKind::chacha20_poly1305: return "ChaCha20-Poly1305";
    }
    return "";
}

// The size of the key in bytes: 16 or 32.
constexpr usize key_size(CipherKind kind) { return kind == CipherKind::aes_128_gcm ? 16 : 32; }
inline constexpr usize nonce_size = 12;
inline constexpr usize tag_size = 16;

// The most bytes that one call of `Cipher::seal` can encrypt: 64 GiB - 32 for AES-GCM, and
// 256 GiB - 64 for ChaCha20-Poly1305. After that, the number of the block would start again, and
// the same secret bytes would be used twice.
constexpr usize max_data_size(CipherKind kind) {
    return kind == CipherKind::chacha20_poly1305 ? (usize(1) << 38) - 64 : (usize(1) << 36) - 32;
}

// Encrypts and decrypts with one key.
//
// The nonce is a number that is not secret, but must be another one for each call of `seal` with
// the same key. Otherwise everything can be read and forged. The functions panic if the size of the
// key, the nonce or the tag is wrong.
class Cipher {
public:
    Cipher(CipherKind kind, Span<const u8> key, Engine engine = Engine::best);
    Cipher(const Cipher&) = default;
    Cipher& operator=(const Cipher&) = default;
    ~Cipher() { erase(this, sizeof *this); }

    // Encrypts the data in place, and writes the 16 bytes that `open` checks to `tag`. They also
    // protect `extra`, which is not encrypted. Panics if there are more than `max_data_size` bytes
    // of data, or 2^61 or more of `extra`.
    void seal(Span<const u8> nonce, Span<const u8> extra, Span<u8> data, Span<u8> tag) const;
    // Decrypts the data in place. Returns false, and leaves them as they are, if anything is
    // different from what `seal` has made. This includes data that are too long for `seal`.
    [[nodiscard]] bool open(Span<const u8> nonce, Span<const u8> extra, Span<u8> data,
                            Span<const u8> tag) const;

private:
    void compute_tag(const u8* nonce, Span<const u8> extra, Span<const u8> data, u8* tag) const;
    void encrypt(const u8* nonce, Span<u8> data) const;
    void add_aes_stream(const u8* nonce, u32 counter, Span<u8> data) const;
    void add_to_ghash(u8* sum, Span<const u8> data) const;

    CipherKind kind_;
    bool is_fast_;  // AES with the instructions of the processor
    u32 rounds_ = 0;
    union {
        AesKeys fast_keys_;    // AES, if `is_fast_`
        u64 round_keys_[120];  // otherwise, with the bits in another order
        u8 key_[32];           // ChaCha20
    };
    u8 hash_key_[16] = {};  // GCM
};

}  // namespace crypto
