// Checksums that find damage. They do not protect against anybody who wants to deceive.
export module zlib:checksum;

import core;

export namespace zlib {

using core::i32, core::Location, core::Span, core::Str, core::u16, core::u32, core::u64, core::u8,
    core::usize;

// The CRC-32 that gzip and zip use. For data in pieces, pass the result for the pieces before.
u32 crc32(Span<const u8> data, u32 before = 0);
// The faster and weaker checksum of the zlib format.
u32 adler32(Span<const u8> data, u32 before = 1);

// The checksum of A followed by B, from the checksums of both and the size of B.
u32 combine_crc32(u32 a, u32 b, u64 size_of_b);
u32 combine_adler32(u32 a, u32 b, u64 size_of_b);

}  // namespace zlib
