// Nothing here is exported. Understanding what a client sends. This code does not read by itself:
// it gets bytes, and says what they mean.
//
// It is strict. If a server and a proxy before it disagree about where a request ends, an attacker
// can hide a second request in the first one. So everything that is not clear is refused.
export module http:incoming;

import core;
import collections;
import text;
import :client;

using core::Option, core::Span, core::Str, core::u16, core::u64, core::u8, core::usize;
using text::String;

// The first part of a request.
struct Incoming {
    String method{};
    String target{};  // as it was sent
    String path{};    // decoded, without what follows the `?`
    String host{};
    collections::Vec<http::Response::Header> headers{};
    bool is_11 = false;  // HTTP/1.1, and not 1.0
    bool keeps_connection = false;
    bool expects_continue = false;  // waits for a permission before it sends the body
    bool is_chunked = false;
    u64 size = 0;  // of the body, if it is not chunked
};

// How many bytes the first part has, with the empty line at its end. Nothing if that has not
// arrived. `checked` remembers how much was looked at, and must be 0 at the start.
Option<usize> find_end_of_head(Span<const u8> data, usize& checked);

// Reads the first part. Fails with the status that the client should get.
core::Result<Incoming, u16> parse_head(Span<const u8> data);

// Takes a body apart that comes in pieces with their sizes.
class ChunkDecoder {
public:
    enum class Status : u8 {
        ok,     // needs more data, or more space
        end,    // the rest of the data belongs to the next request
        wrong,
    };
    // Moves bytes from the start of `data` to `space`, and shortens both.
    Status step(Span<const u8>& data, Span<u8>& space);

private:
    enum class State : u8 {
        first_digit, digits, extension, end_of_size, content, after_content, end_of_content,
        line, in_line, end_of_line, last_end, end, wrong,
    };
    State next(u8 byte);

    State state_ = State::first_digit;
    u64 rest_ = 0;
    usize extra_ = 0;  // bytes without content since the last content
};
