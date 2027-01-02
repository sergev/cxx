// Nothing here is exported. One connection to a server, and reading what it sends.
export module http:connection;

import core;
import alloc;
import io;
import net;
import sync;
import text;
import time;
import tls;
import x509;
import :error;
import :url;
import :proxy;

using core::Span, core::u64, core::u8;
using time::Duration, time::Instant;

struct Limits {
    Duration connecting;  // for everything until the first request can be sent
    Duration patience;    // after so much time,
    u64 bytes;            // so much must have arrived
    const sync::Atomic<bool>* stop;  // if it is true, give up at once; or null

    bool is_stopped() const { return stop && stop->load(); }
};

// A TcpStream that gives up if it takes too long.
class Watched : public io::Reader, public io::Writer {
public:
    Watched(net::TcpStream stream, const Limits& limits, Instant deadline)
        : stream_(core::move(stream)), limits_(limits), deadline_(deadline) {}

    io::Result<usize> read(Span<u8> buffer) override;
    io::Result<usize> write(Span<const u8> data) override;
    // From now on, only the speed matters.
    void start_transfer();
    // Whether the connection still exists, and nothing has arrived. Otherwise it cannot be used
    // again, because this may have taken a byte.
    bool is_idle();
    // Whether the last error came from here.
    bool is_slow() const { return is_slow_; }
    bool is_stopped() const { return limits_.is_stopped(); }

private:
    template <class F> io::Result<usize> run(F&& function);

    net::TcpStream stream_;
    Limits limits_;
    Option<Instant> deadline_;
    Instant start_ = Instant::now();
    u64 count_ = 0;  // since the start
    bool is_slow_ = false;
};

class Connection {
public:
    static http::Result<alloc::Box<Connection>> open(const http::Url& url, const Option<Proxy>& proxy,
                                                     const x509::Roots* roots, const Limits& limits);
    // Only for `open`.
    Connection(net::TcpStream stream, const Limits& limits, Instant deadline)
        : stream_(core::move(stream), limits, deadline) {}
    Connection(const Connection&) = delete;

    http::Result<void> send(Str text, Span<const u8> body = {});
    // A line without its end. Valid until the next call. All lines together can have as many bytes
    // as `start_lines` allows.
    http::Result<Str> read_line();
    void start_lines() { line_bytes_ = 65536; }
    // At most so many bytes, as soon as there are any. None at the end.
    http::Result<Span<const u8>> read_some(u64 limit);
    void start_transfer() { stream_.start_transfer(); }

    // Whether it can be used for another request. If not, it must not be used at all. There may be
    // something that nobody has asked for, or the server has ended it in the meantime.
    bool is_reusable() { return start_ == end_ && stream_.is_idle(); }
    // Whether anything has arrived since the last call of `send`.
    bool has_answer() const { return has_answer_; }

private:
    http::Error error_of(io::Error error);
    http::Result<bool> fill();
    http::Result<void> ask_proxy(const http::Url& url, const Proxy& proxy);

    Watched stream_;
    Option<tls::Client> secure_;
    usize line_bytes_ = 0;
    bool has_answer_ = false;
    usize start_ = 0, end_ = 0;
    u8 buffer_[16384];
};

// A number of digits and nothing else.
Option<u64> parse_number(Str text, core::u32 base);
// Reads "HTTP/1.1 200 OK". Returns the status, and whether the version is 1.1.
struct StatusLine {
    u16 status;
    bool is_11;
};
Option<StatusLine> parse_status(Str line);
