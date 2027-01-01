// Package `zlib`: compression without loss, in the formats deflate (RFC 1951), zlib (RFC 1950) and
// gzip (RFC 1952).
//
//     auto packed = zlib::compress(data, {.format = zlib::Format::gzip});
//     auto data = zlib::decompress(packed, zlib::Format::gzip, 1 << 20);  // at most 1 MiB
//     if (!data)
//         io::eprintln("cannot unpack: {}", data.error());
//
// `Deflater` and `Inflater` do the same for data that come in pieces.
//
// The algorithms are those of zlib 1.3.2.1 by Jean-loup Gailly and Mark Adler, and the compressed
// data are the same, byte for byte. This is an altered version and not the original; see LICENSE.
export module zlib;

export import :checksum;
export import :format;
export import :inflate;
export import :deflate;
