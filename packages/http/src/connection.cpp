module http;

import core;
import alloc;
import fmt;
import io;
import net;
import sys;
import text;
import time;
import tls;
import x509;

using http::Error, http::ErrorKind, http::Url;

// Watched

template <class F>
io::Result<usize> Watched::run(F&& function) {
    for (;;) {
        if (is_stopped())
            return io::Error(sys::Error(io::ErrorKind::canceled));
        const Instant now = Instant::now();
        Duration rest;
        if (deadline_) {
            rest = *deadline_ - now;
        } else {
            rest = start_ + limits_.patience - now;
            if (rest <= Duration() && count_ >= limits_.bytes) {
                start_ = now;
                count_ = 0;
                rest = limits_.patience;
            }
        }
        if (rest <= Duration()) {
            is_slow_ = true;
            return io::Error(sys::Error(io::ErrorKind::timed_out));
        }
        // Nobody can wake this thread, so it looks from time to time.
        stream_.set_timeout(limits_.stop ? core::min(rest, time::milliseconds(100)) : rest);
        auto result = function();
        if (result)
            count_ += *result;
        else if (result.error().is(io::ErrorKind::timed_out))
            continue;  // the time is over, so this decides what it means
        return result;
    }
}

io::Result<usize> Watched::read(Span<u8> buffer) {
    return run([&] { return stream_.read(buffer); });
}
io::Result<usize> Watched::write(Span<const u8> data) {
    return run([&] { return stream_.write(data); });
}
void Watched::start_transfer() {
    deadline_ = core::none;
    start_ = Instant::now();
    count_ = 0;
}

bool Watched::is_idle() {
    stream_.set_timeout(Duration());
    u8 byte[1];
    auto result = stream_.read(byte);
    return !result && result.error().is(io::ErrorKind::timed_out);
}

// Connection

static Error canceled() { return {ErrorKind::canceled, String("the request was canceled")}; }

http::Error Connection::error_of(io::Error error) {
    if (stream_.is_stopped())
        return canceled();
    if (stream_.is_slow())
        return {ErrorKind::timed_out, String("the server is too slow")};
    if (secure_)
        if (auto problem = secure_->problem();
            problem && problem->kind != tls::ErrorKind::connection)
            return {problem->kind == tls::ErrorKind::connection_lost ? ErrorKind::connection_lost
                                                                     : ErrorKind::insecure,
                    String(problem->message())};
    return {ErrorKind::connection_lost, fmt::format("the connection was lost: {}", error)};
}

// Tries the addresses of a host one after the other.
static io::Result<net::TcpStream> connect(Str host, u16 port, Instant deadline,
                                         const Limits& limits) {
    auto addresses = net::lookup(host);
    if (!addresses)
        return addresses.error();
    io::Error last = sys::Error(io::ErrorKind::host_not_found);
    for (usize i = 0; i < addresses->size(); i++) {
        Duration rest = deadline - Instant::now();
        if (rest <= Duration() || limits.is_stopped())
            return io::Error(sys::Error(io::ErrorKind::timed_out));
        // One that does not answer must not use up all of the time. This happens with IPv6.
        if (i + 1 < addresses->size())
            rest = rest / 3;
        auto stream = net::TcpStream::connect({(*addresses)[i], port}, rest);
        if (stream)
            return stream;
        last = stream.error();
    }
    return last;
}

http::Result<alloc::Box<Connection>> Connection::open(const Url& url, const Option<Proxy>& proxy,
                                                      const x509::Roots* roots,
                                                      const Limits& limits) {
    const Instant deadline = Instant::now() + limits.connecting;
    Str host = proxy ? Str(proxy->host) : Str(url.host);
    if (limits.is_stopped())
        return canceled();
    auto stream = connect(host, proxy ? proxy->port : url.port, deadline, limits);
    if (limits.is_stopped())
        return canceled();
    if (!stream)
        return Error{ErrorKind::no_connection,
                     fmt::format("no connection to {}'{}': {}", proxy ? Str("the proxy ") : Str(),
                                 host, stream.error())};
    (void)stream->set_no_delay(true);  // otherwise it is only slower
    auto result = alloc::Box<Connection>::make(*core::move(stream), limits, deadline);
    if (!url.is_secure)
        return result;
    if (proxy)
        if (auto r = result->ask_proxy(url, *proxy); !r)
            return core::move(r).error();
    const Str protocols[] = {"http/1.1"};
    auto secure = tls::Client::connect(result->stream_, result->stream_, url.host,
                                       {.roots = *roots, .protocols = protocols});
    if (secure) {
        result->secure_.emplace(*core::move(secure));
        return result;
    }
    if (limits.is_stopped())
        return canceled();
    const tls::Error& error = secure.error();
    if (result->stream_.is_slow())
        return Error{ErrorKind::timed_out, fmt::format("'{}' does not answer in time", url.host)};
    const ErrorKind kind = error.kind == tls::ErrorKind::certificate ? ErrorKind::certificate
                           : error.kind == tls::ErrorKind::connection ||
                                   error.kind == tls::ErrorKind::connection_lost
                               ? ErrorKind::connection_lost
                               : ErrorKind::insecure;
    return Error{kind, fmt::format("no secure connection to '{}': {}", url.host, error)};
}

// Asks for a connection to the server, through which everything goes without being changed.
http::Result<void> Connection::ask_proxy(const Url& url, const Proxy& proxy) {
    String target = text::contains(url.host, ":") ? fmt::format("[{}]:{}", url.host, url.port)
                                                  : fmt::format("{}:{}", url.host, url.port);
    String request = fmt::format("CONNECT {} HTTP/1.1\r\nHost: {}\r\n", target, target);
    if (!proxy.authorization.is_empty())
        request.append(fmt::format("Proxy-Authorization: {}\r\n", proxy.authorization));
    request.append("\r\n");
    if (auto r = send(request); !r)
        return r;
    start_lines();
    Option<StatusLine> status;
    for (;;) {
        auto line = read_line();
        if (!line)
            return core::move(line).error();
        if (!status) {
            status = parse_status(*line);
            if (!status)
                return Error{ErrorKind::proxy, String("the answer of the proxy is not valid")};
        } else if (line->is_empty()) {
            break;
        }
    }
    if (status->status == 407)
        return Error{ErrorKind::proxy, String("the proxy demands a user name and a password")};
    if (status->status < 200 || status->status > 299)
        return Error{ErrorKind::proxy, fmt::format("the proxy refuses a connection to '{}' with status {}",
                                                   url.host, status->status)};
    if (start_ != end_)  // the server cannot speak first
        return Error{ErrorKind::proxy, String("the answer of the proxy is not valid")};
    return {};
}

http::Result<void> Connection::send(Str text, Span<const u8> body) {
    has_answer_ = false;
    io::Writer& target = secure_ ? static_cast<io::Writer&>(*secure_) : stream_;
    auto result = target.write_text(text);
    if (result && !body.is_empty())
        result = target.write_all(body);
    if (!result)
        return error_of(result.error());
    return {};
}

// Gets more data. Returns false at the end.
http::Result<bool> Connection::fill() {
    if (start_ == end_)
        start_ = end_ = 0;
    if (end_ == sizeof buffer_ && start_ > 0) {
        __builtin_memmove(buffer_, buffer_ + start_, end_ - start_);
        end_ -= start_;
        start_ = 0;
    }
    Span<u8> space(buffer_ + end_, sizeof buffer_ - end_);
    auto size = secure_ ? secure_->read(space) : stream_.read(space);
    if (!size)
        return error_of(size.error());
    end_ += *size;
    has_answer_ |= *size > 0;
    return *size > 0;
}

http::Result<Str> Connection::read_line() {
    usize checked = 0;
    for (;;) {
        for (usize i = start_ + checked; i < end_; i++) {
            if (buffer_[i] != '\n')
                continue;
            const usize size = i - start_;
            Str line(reinterpret_cast<const char*>(buffer_ + start_), size);
            start_ = i + 1;
            if (size + 1 > line_bytes_)
                return Error{ErrorKind::protocol, String("the headers of the answer are too long")};
            line_bytes_ -= size + 1;
            return text::ends_with(line, "\r") ? line.slice(0, size - 1) : line;
        }
        checked = end_ - start_;
        if (checked == sizeof buffer_)
            return Error{ErrorKind::protocol, String("the headers of the answer are too long")};
        auto has_more = fill();
        if (!has_more)
            return core::move(has_more).error();
        if (!*has_more)
            return Error{ErrorKind::connection_lost,
                         String("the connection has ended before the answer")};
    }
}

http::Result<Span<const u8>> Connection::read_some(u64 limit) {
    if (start_ == end_) {
        auto has_more = fill();
        if (!has_more)
            return core::move(has_more).error();
        if (!*has_more)
            return Span<const u8>();
    }
    const usize size = static_cast<usize>(core::min(u64(end_ - start_), limit));
    Span<const u8> result(buffer_ + start_, size);
    start_ += size;
    return result;
}

Option<u64> parse_number(Str text, core::u32 base) {
    if (text.is_empty() || text[0] == '+' || text[0] == '-')
        return core::none;
    auto number = text::parse<u64>(text, base);
    if (!number)
        return core::none;
    return *number;
}

Option<StatusLine> parse_status(Str line) {
    auto rest = text::strip_prefix(line, "HTTP/1.");
    if (!rest || rest->size() < 5 || ((*rest)[0] != '0' && (*rest)[0] != '1') || (*rest)[1] != ' ' ||
        (rest->size() > 5 && (*rest)[5] != ' '))
        return core::none;
    auto status = parse_number(rest->slice(2, 5), 10);
    if (!status || *status < 100)
        return core::none;
    return StatusLine{static_cast<u16>(*status), (*rest)[0] == '1'};
}
