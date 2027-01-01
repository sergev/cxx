// Package `sha256`: checksums that nobody can forge (FIPS 180-4).
//
//     io::println("{}", sha256::hex_of("abc"));
//
//     sha256::Hasher hasher;          // for data that come in pieces
//     hasher.add(first).add(second);
//     io::println("{}", hasher.finish_hex());
export module sha256;

import core;
import text;

export namespace sha256 {

using core::Span, core::Str, core::u32, core::u64, core::u8, core::usize;
using text::String;

// The 256 bits of the result.
struct Digest {
    u8 bytes[32];
    friend constexpr bool operator==(const Digest&, const Digest&) = default;
};

class Hasher {
public:
    Hasher& add(Span<const u8> data);
    Hasher& add(Str text) { return add(core::bytes_of(text)); }

    // The checksum of everything that was added. This object can be used further.
    Digest finish() const;
    // As 64 lowercase hexadecimal digits.
    String finish_hex() const;

private:
    void add_block(const u8* block);

    u32 state_[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                     0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    u64 size_ = 0;    // of everything so far
    u8 rest_[64];     // what does not fill a block yet
};

inline Digest of(Span<const u8> data) { return Hasher().add(data).finish(); }
inline Digest of(Str text) { return Hasher().add(text).finish(); }
inline String hex_of(Span<const u8> data) { return Hasher().add(data).finish_hex(); }
inline String hex_of(Str text) { return Hasher().add(text).finish_hex(); }

}  // namespace sha256
