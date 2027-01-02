module http;

import core;
import alloc;
import fmt;
import io;
import text;
import zlib;

using http::Error, http::ErrorKind;

// Compressed data can go on for ever without containing anything, so they have a limit too. Those
// of a small file are larger than the file.
static u64 most_compressed(u64 limit) {
    return limit > core::max_of<u64> / 4 ? core::max_of<u64> : 2 * limit + 1024;
}

Body::Body(io::Writer& output, u64 limit, bool is_compressed)
    : output_(output), limit_(limit), most_(is_compressed ? most_compressed(limit) : limit) {
    if (is_compressed)
        unpacker_ = alloc::Box<Unpacker>::make();
}

Error Body::too_large() {
    return {ErrorKind::too_large, String("the file is too large")};
}

http::Result<void> Body::pass(Span<const u8> data) {
    if (data.size() > limit_ - size_)
        return too_large();
    if (auto r = output_.write_all(data); !r)
        return Error{ErrorKind::output, fmt::format("cannot write the file: {}", r.error())};
    size_ += data.size();
    return {};
}

http::Result<void> Body::write(Span<const u8> data) {
    received_ += data.size();
    if (!unpacker_)
        return pass(data);
    Unpacker& unpacker = **unpacker_;
    for (;;) {
        if (unpacker.is_complete) {
            if (data.is_empty())
                return {};
            unpacker.inflater.reset();  // the format allows several parts
            unpacker.is_complete = false;
        }
        Span<u8> space(unpacker.buffer);
        const zlib::Status status = unpacker.inflater.step(data, space);
        if (auto r = pass({unpacker.buffer, sizeof unpacker.buffer - space.size()}); !r)
            return r;
        switch (status) {
        case zlib::Status::ok: break;
        case zlib::Status::end: unpacker.is_complete = true; break;
        case zlib::Status::stuck: return {};  // until more arrives
        default:
            return Error{ErrorKind::protocol, fmt::format("the compressed file is damaged: {}",
                                                          unpacker.inflater.message())};
        }
    }
}

http::Result<void> Body::finish() {
    // Some servers call an empty file compressed.
    if (unpacker_ && received_ > 0 && !(*unpacker_)->is_complete)
        return Error{ErrorKind::connection_lost, String("only a part of the file has arrived")};
    if (auto r = output_.flush(); !r)
        return Error{ErrorKind::output, fmt::format("cannot write the file: {}", r.error())};
    return {};
}
