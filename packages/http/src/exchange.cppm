// Nothing here is exported. One request and its answer after the other, without knowing where they
// come from.
export module http:exchange;

import core;
import collections;
import io;
import net;
import text;
import :incoming;
import :server;

using core::Option, core::Span, core::u16, core::u64, core::u8, core::usize;

// What a connection wants to know, to measure the time.
class Watcher {
public:
    // Before waiting for the next request. Returns false if there should be none.
    virtual bool start_idle() { return true; }
    virtual void start_head() {}
    virtual void start_transfer() {}
    // Whether the connection should be used for another request.
    virtual bool is_ending() const { return false; }

protected:
    ~Watcher() = default;
};

// What the client sends, with a buffer.
class Input {
public:
    explicit Input(io::Reader& source) : source_(source) {}

    Span<const u8> data() const { return buffer_.slice(start_, end_); }
    void skip(usize size) { start_ += size; }
    // Gets more. Returns false at the end. There must be less than `limit` bytes in the buffer.
    io::Result<bool> fill(usize limit);
    // Reads past the buffer. Only if that is empty.
    io::Result<usize> read_directly(Span<u8> buffer) { return source_.read(buffer); }

private:
    io::Reader& source_;
    collections::Vec<u8> buffer_;
    usize start_ = 0, end_ = 0;
};

class RequestBody : public io::Reader {
public:
    RequestBody(Input& input, io::Writer& output, const Incoming& head, u64 limit)
        : input_(input), output_(output), rest_(head.size), limit_(limit),
          is_chunked_(head.is_chunked), must_permit_(head.expects_continue) {
        is_finished_ = !is_chunked_ && rest_ == 0;
    }

    io::Result<usize> read(Span<u8> buffer) override;
    // Some clients wait for a permission before they send a body. This must come before the answer,
    // so it is given now if the answer is not a refusal.
    void start_answer(bool is_refusal);
    // Whether the next request can be found soon.
    bool can_skip() const;
    // Reads the rest. Returns false if the connection cannot be used any more.
    bool skip();
    bool is_finished() const { return is_finished_; }
    // What the client should hear if reading has failed, or 0.
    u16 problem() const { return problem_; }

private:
    io::Result<usize> read_chunks(Span<u8> buffer);
    io::Result<void> permit();

    Input& input_;
    io::Writer& output_;
    u64 rest_, limit_;
    bool is_chunked_, must_permit_, is_finished_, is_answered_ = false;
    u16 problem_ = 0;
    ChunkDecoder decoder_;
};

// Tells a client that it cannot have what it wants.
void refuse_request(io::Writer& output, u16 status);

// Where the requests come from.
struct Origin {
    net::SocketAddress remote;
    bool is_secure;
};

// Why the requests have ended.
enum class Ending : u8 {
    done,      // everything was sent, and the client knows that this is the end
    unread,    // the client may still be sending
    broken,
};
Ending serve_all(io::Reader& input, io::Writer& output, http::Handler handler,
                 const http::ServerOptions& options, const Origin& origin, Watcher& watcher);
