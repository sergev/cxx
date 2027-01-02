import core;
import collections;
import test;
import zlib;

using collections::Vec;
using core::Span, core::u32, core::u8, core::usize;

static test::Case known{"known checksums", [] {
    test::equal(zlib::crc32(Span<const u8>()), 0u);
    test::equal(zlib::crc32(core::bytes_of("123456789")), 0xcbf43926u);
    test::equal(zlib::adler32(Span<const u8>()), 1u);
    test::equal(zlib::adler32(core::bytes_of("Wikipedia")), 0x11e60398u);
}};

static test::Case pieces{"checksums of pieces", [] {
    Vec<u8> data;
    for (u32 i = 0; i < 100'000; i++)
        data.push(static_cast<u8>(255 - i * i % 7));
    u32 crc = zlib::crc32(data), adler = zlib::adler32(data);
    for (usize size : {0, 1, 2, 3, 15, 5552, 19999, 24575, 24576, 49160, 99999}) {
        auto a = data.slice(0, size), b = data.slice(size, data.size());
        test::equal(zlib::crc32(b, zlib::crc32(a)), crc);
        test::equal(zlib::adler32(b, zlib::adler32(a)), adler);
        test::equal(zlib::combine_crc32(zlib::crc32(a), zlib::crc32(b), b.size()), crc);
        test::equal(zlib::combine_adler32(zlib::adler32(a), zlib::adler32(b), b.size()), adler);
    }
    // The same as one byte after the other
    u32 slow = 0;
    for (u8 byte : data)
        slow = zlib::crc32({&byte, 1}, slow);
    test::equal(crc, slow);
    // Sizes that do not fit into 32 bits: 2^33 zeros, doubled from a single one.
    u8 zero[1] = {};
    u32 zeros = zlib::crc32(zero), zeros_adler = zlib::adler32(zero);
    for (int i = 0; i < 32; i++) {
        zeros = zlib::combine_crc32(zeros, zeros, 1ull << i);
        zeros_adler = zlib::combine_adler32(zeros_adler, zeros_adler, 1ull << i);
    }
    u32 twice = zlib::combine_crc32(zeros, zeros, 1ull << 32);
    u32 step = zlib::combine_crc32(crc, zeros, 1ull << 32);
    test::equal(zlib::combine_crc32(crc, twice, 1ull << 33),
                zlib::combine_crc32(step, zeros, 1ull << 32));
    test::equal(zeros_adler, static_cast<u32>((1ull << 32) % 65521) << 16 | 1);
}};
