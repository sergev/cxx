// Nothing here is exported. Writing the file of an answer, and decompressing it before.
export module http:body;

import core;
import alloc;
import io;
import zlib;
import :error;

using core::Option, core::Span, core::u64, core::u8, core::usize;

class Body {
public:
    // Accepts a file of at most `limit` bytes, after decompressing.
    Body(io::Writer& output, u64 limit, bool is_compressed);

    // How many bytes can still come.
    u64 space() const { return most_ - received_; }
    // The next bytes as they have arrived, at most `space()`.
    http::Result<void> write(Span<const u8> data);
    // After the last ones. Fails if the compressed data have no end.
    http::Result<void> finish();
    // Of the file.
    u64 size() const { return size_; }

    static http::Error too_large();

private:
    struct Unpacker {
        zlib::Inflater inflater{zlib::Format::gzip};
        bool is_complete = false;
        u8 buffer[32768];
    };
    http::Result<void> pass(Span<const u8> data);

    io::Writer& output_;
    u64 limit_, most_;
    u64 received_ = 0, size_ = 0;
    Option<alloc::Box<Unpacker>> unpacker_;
};
