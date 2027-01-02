// Checksums that nobody can forge (FIPS 180-4).
export module crypto:hash;

import core;
import :secret;
import :engine;

export namespace crypto {

enum class HashKind : u8 { sha256, sha384, sha512 };

// The size of the result in bytes: 32, 48 or 64.
constexpr usize digest_size(HashKind kind) {
    return kind == HashKind::sha256 ? 32 : kind == HashKind::sha384 ? 48 : 64;
}
inline constexpr usize max_digest_size = 64;

// The result.
class Digest {
public:
    Digest() = default;  // empty
    // Panics if there are more than 64 bytes.
    explicit Digest(Span<const u8> bytes) : bytes_(bytes) {}

    Span<const u8> bytes() const { return bytes_.bytes(); }
    usize size() const { return bytes_.size(); }
    friend bool operator==(const Digest& a, const Digest& b) {
        return is_same_secret(a.bytes(), b.bytes());
    }

private:
    Secret<max_digest_size> bytes_;  // often it is a key
};

// For data that come in pieces.
class Hasher {
public:
    explicit Hasher(HashKind kind = HashKind::sha256, Engine engine = Engine::best);
    Hasher(const Hasher&) = default;
    Hasher& operator=(const Hasher&) = default;
    ~Hasher() { erase(this, sizeof *this); }

    HashKind kind() const { return kind_; }
    Hasher& add(Span<const u8> data);
    Hasher& add(Str text) { return add(core::bytes_of(text)); }

    // The checksum of everything that was added. This object can be used further.
    Digest finish() const;

private:
    void add_blocks(const u8* blocks, usize count);
    usize block_size() const { return kind_ == HashKind::sha256 ? 64 : 128; }

    HashKind kind_;
    bool is_fast_;  // with the instructions of the processor
    union {
        u32 narrow_[8];  // for SHA-256
        u64 wide_[8];
    };
    u64 size_ = 0;  // of everything so far
    u8 rest_[128];  // what does not fill a block yet
};

inline Digest hash(HashKind kind, Span<const u8> data) { return Hasher(kind).add(data).finish(); }

}  // namespace crypto
