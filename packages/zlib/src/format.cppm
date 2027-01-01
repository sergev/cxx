// What compressing and decompressing have in common.
export module zlib:format;

import core;
import :checksum;

export namespace zlib {

enum class Format : u8 {
    raw,        // only deflate data, as in a zip file: no header and no checksum
    zlib,       // with a header of 2 bytes and an Adler-32
    gzip,       // with a header of at least 10 bytes, a CRC-32 and the size
    automatic,  // zlib or gzip, whatever the header says; only for decompressing
};

// How much of the output a step must produce.
enum class Flush : u8 {
    none,     // what is convenient
    partial,  // everything so far, followed by up to 10 bits
    sync,     // everything so far, up to the end of a byte
    full,     // the same, and what follows does not refer to anything before it
    finish,   // everything: the input is complete
};

enum class Status : u8 {
    ok,                // something was done; call again
    end,               // the compressed data are complete
    needs_dictionary,  // `Inflater::set_dictionary` must be called first
    stuck,             // nothing can be done without more input or more space for the output
    corrupt,           // the input is not valid; `Inflater::message` says why
};

// Why data cannot be decompressed.
struct Error {
    enum class Kind : u8 {
        corrupt,           // the data are not valid
        incomplete,        // the end is missing
        too_large,         // the result would be larger than the limit
        needs_dictionary,  // they were compressed with a dictionary
    };
    Kind kind;
    Str description;
    constexpr Str message() const { return description; }
};

}  // namespace zlib
