module http;

import core;
import algo;
import collections;
import fmt;
import io;
import net;
import text;
import time;

using http::ServerOptions, http::ServerRequest, http::ServerResponse;

// Input

io::Result<bool> Input::fill(usize limit) {
    if (start_ == end_)
        start_ = end_ = 0;
    if (end_ == buffer_.size()) {
        if (start_ > 0) {
            __builtin_memmove(buffer_.data(), buffer_.data() + start_, end_ - start_);
            end_ -= start_;
            start_ = 0;
        } else {
            buffer_.resize(core::min(core::max(2 * end_, 4096), limit), 0);
        }
    }
    auto count = source_.read(buffer_.slice(end_, buffer_.size()));
    if (!count)
        return count.error();
    end_ += *count;
    return *count > 0;
}

// RequestBody

io::Result<usize> RequestBody::read(Span<u8> buffer) {
    if (buffer.is_empty() || is_finished_)
        return 0;
    if (problem_ != 0)
        return io::Error::invalid_data();
    if (must_permit_ && !is_answered_)
        if (auto r = permit(); !r)
            return r.error();
    auto count = is_chunked_ ? read_chunks(buffer) : [&]() -> io::Result<usize> {
        buffer = buffer.slice(0, static_cast<usize>(core::min(rest_, u64(buffer.size()))));
        Span<const u8> ready = input_.data();
        if (ready.is_empty())
            return input_.read_directly(buffer);
        const usize size = core::min(ready.size(), buffer.size());
        __builtin_memcpy(buffer.data(), ready.data(), size);
        input_.skip(size);
        return size;
    }();
    if (!count) {
        if (problem_ == 0)
            problem_ = count.error().is(io::ErrorKind::timed_out) ? 408 : 400;
        return count;
    }
    if (is_chunked_)
        return count;
    if (*count == 0) {
        problem_ = 400;
        return io::Error::unexpected_end();
    }
    rest_ -= *count;
    is_finished_ = rest_ == 0;
    return count;
}

io::Result<void> RequestBody::permit() {
    must_permit_ = false;
    if (auto r = output_.write_text("HTTP/1.1 100 Continue\r\n\r\n"); !r)
        return r;
    return output_.flush();
}

void RequestBody::start_answer(bool is_refusal) {
    if (must_permit_ && !is_refusal)
        (void)permit();  // after an error, the answer fails too
    is_answered_ = true;
}

io::Result<usize> RequestBody::read_chunks(Span<u8> buffer) {
    for (;;) {
        // One byte more than allowed, to see whether there is one.
        const usize size = static_cast<usize>(
            core::min(u64(buffer.size()), limit_ == core::max_of<u64> ? limit_ : limit_ + 1));
        Span<const u8> data = input_.data();
        Span<u8> space = buffer.slice(0, size);
        const usize before = data.size();
        const auto status = decoder_.step(data, space);
        input_.skip(before - data.size());
        const usize count = size - space.size();
        if (status == ChunkDecoder::Status::wrong) {
            problem_ = 400;
            return io::Error::invalid_data();
        }
        if (count > limit_) {
            problem_ = 413;
            return io::Error::too_long();
        }
        limit_ -= count;
        is_finished_ = status == ChunkDecoder::Status::end;
        if (count > 0 || is_finished_)
            return count;
        auto has_more = input_.fill(16384);
        if (!has_more)
            return has_more.error();
        if (!*has_more) {
            problem_ = 400;
            return io::Error::unexpected_end();
        }
    }
}

// It is not worth the time to read a large file that nobody wants.
static constexpr u64 most_skipped = 256 * 1024;

bool RequestBody::can_skip() const {
    return is_finished_ || (problem_ == 0 && !must_permit_ && (is_chunked_ || rest_ <= most_skipped));
}

bool RequestBody::skip() {
    if (!can_skip())
        return false;
    u64 total = 0;
    while (!is_finished_) {
        u8 nothing[4096];
        auto count = read(nothing);
        if (!count || (total += *count) > most_skipped)
            return false;
    }
    return true;
}

// Answers

namespace http {

Str status_text(u16 status) {
    switch (status) {
    case 100: return "Continue";
    case 101: return "Switching Protocols";
    case 200: return "OK";
    case 201: return "Created";
    case 202: return "Accepted";
    case 204: return "No Content";
    case 205: return "Reset Content";
    case 206: return "Partial Content";
    case 300: return "Multiple Choices";
    case 301: return "Moved Permanently";
    case 302: return "Found";
    case 303: return "See Other";
    case 304: return "Not Modified";
    case 307: return "Temporary Redirect";
    case 308: return "Permanent Redirect";
    case 400: return "Bad Request";
    case 401: return "Unauthorized";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 406: return "Not Acceptable";
    case 408: return "Request Timeout";
    case 409: return "Conflict";
    case 410: return "Gone";
    case 411: return "Length Required";
    case 412: return "Precondition Failed";
    case 413: return "Content Too Large";
    case 414: return "URI Too Long";
    case 415: return "Unsupported Media Type";
    case 416: return "Range Not Satisfiable";
    case 417: return "Expectation Failed";
    case 418: return "I'm a teapot";
    case 421: return "Misdirected Request";
    case 422: return "Unprocessable Content";
    case 426: return "Upgrade Required";
    case 428: return "Precondition Required";
    case 429: return "Too Many Requests";
    case 431: return "Request Header Fields Too Large";
    case 500: return "Internal Server Error";
    case 501: return "Not Implemented";
    case 502: return "Bad Gateway";
    case 503: return "Service Unavailable";
    case 504: return "Gateway Timeout";
    case 505: return "HTTP Version Not Supported";
    default: return "";
    }
}

Option<Str> ServerRequest::header(Str name) const {
    for (const Header& header : headers)
        if (is_same(header.name, name))
            return header.value.as_str();
    return core::none;
}

static Option<String> decode_form(Str text) {
    String spaced;
    for (auto [i, part] : algo::enumerate(text::split(text, "+"))) {
        if (i > 0)
            spaced.push(' ');
        spaced.append(part);
    }
    return percent_decode(spaced);
}

Option<String> ServerRequest::parameter(Str name) const {
    auto parts = text::split_once(target, "?");
    if (!parts)
        return core::none;
    for (Str item : text::split(parts->after, "&")) {
        auto pair = text::split_once(item, "=").value_or({item, ""});
        if (auto decoded = decode_form(pair.before); decoded && *decoded == name)
            return decode_form(pair.after);
    }
    return core::none;
}

String date_text(time::Timestamp moment) {
    constexpr Str months = "JanFebMarAprMayJunJulAugSepOctNovDec";
    const auto utc = moment.to_utc();
    const auto date = utc.date();
    const auto month = static_cast<usize>(date.month() - 1) * 3;
    return fmt::format("{}, {:02} {} {:04} {:02}:{:02}:{:02} GMT",
                       time::name(date.weekday()).slice(0, 3), date.day(),
                       months.slice(month, month + 3), date.year(), utc.time().hour(),
                       utc.time().minute(), utc.time().second());
}

// The answer to one request.
class ServerResponse::State : public io::Writer {
public:
    State(io::Writer& output, const Incoming* head, RequestBody* body, const Watcher* watcher)
        : output_(output), body_(body), watcher_(watcher), is_11_(!head || head->is_11),
          has_body_(!head || head->method != "HEAD"), keeps_(head && head->keeps_connection) {}

    // Sends the first part.
    void begin(u16 status, Option<u64> size, Location at);
    io::Result<usize> write(Span<const u8> data) override;
    io::Result<void> flush() override;
    // Returns whether the client has got everything.
    bool finish();

    bool is_started = false, is_canceled = false;
    bool keeps_connection() const { return keeps_; }
    io::Result<void> result() const {
        if (error_)
            return *error_;
        return {};
    }
    String headers;

private:
    void send(Span<const u8> data) {
        if (!error_)
            if (auto r = output_.write_all(data); !r)
                error_ = r.error();
    }
    void send_chunk(Span<const u8> data);

    io::Writer& output_;
    RequestBody* body_;
    const Watcher* watcher_;
    bool is_11_, has_body_, keeps_, is_chunked_ = false;
    Option<u64> rest_{};
    Option<io::Error> error_{};
    Vec<u8> pending_{};  // for the next chunk
};

void ServerResponse::State::begin(u16 status, Option<u64> size, Location at) {
    core::check(!is_started, "the response was sent before", at);
    core::check(status >= 200 && status <= 599, "the status is not from 200 to 599", at);
    is_started = true;
    if (body_)
        body_->start_answer(status >= 300);
    const bool is_empty = status == 204 || status == 304;
    if (is_empty)
        has_body_ = false;
    is_chunked_ = !size && is_11_ && !is_empty;
    if (!size && !is_11_ && has_body_)
        keeps_ = false;  // the end of the connection is the end of the body
    if ((body_ && !body_->can_skip()) || (watcher_ && watcher_->is_ending()))
        keeps_ = false;
    rest_ = size;
    String head = fmt::format("HTTP/1.1 {} {}\r\nDate: {}\r\n", status, status_text(status),
                              date_text(time::Timestamp::now()));
    if (is_chunked_)
        head.append("Transfer-Encoding: chunked\r\n");
    else if (size && !is_empty)
        fmt::append(head, "Content-Length: {}\r\n", *size);
    if (!keeps_)
        head.append("Connection: close\r\n");
    else if (!is_11_)
        head.append("Connection: keep-alive\r\n");
    head.append(headers);
    head.append("\r\n");
    send(core::bytes_of(head));
}

void ServerResponse::State::send_chunk(Span<const u8> data) {
    if (data.is_empty())
        return;  // this would be the end
    send(core::bytes_of(fmt::format("{:x}\r\n", data.size())));
    send(data);
    send(core::bytes_of("\r\n"));
}

io::Result<usize> ServerResponse::State::write(Span<const u8> data) {
    constexpr usize piece = 8192;
    if (rest_) {
        if (data.size() > *rest_)
            return io::Error::too_long();
        *rest_ -= data.size();
    }
    if (has_body_ && !is_chunked_) {
        send(data);
    } else if (has_body_) {
        if (pending_.size() + data.size() >= piece) {
            send_chunk(pending_);
            pending_.clear();
        }
        if (data.size() >= piece)
            send_chunk(data);
        else
            pending_.append(data);
    }
    if (error_)
        return *error_;
    return data.size();
}

io::Result<void> ServerResponse::State::flush() {
    send_chunk(pending_);
    pending_.clear();
    if (!error_)
        if (auto r = output_.flush(); !r)
            error_ = r.error();
    return result();
}

bool ServerResponse::State::finish() {
    if (is_canceled)
        return false;
    if (has_body_ && is_chunked_) {
        send_chunk(pending_);
        pending_.clear();
        send(core::bytes_of("0\r\n\r\n"));
    }
    return flush() && (!rest_ || *rest_ == 0 || !has_body_);
}

void ServerResponse::cancel() { state_.is_canceled = true; }
bool ServerResponse::is_started() const { return state_.is_started; }

static void append_header(String& out, Str name, Str value) {
    out.append(name);
    out.append(": ");
    for (char32_t c : text::characters(value))
        out.push(c < ' ' || c == 0x7f ? U' ' : c);
    out.append("\r\n");
}

static void check_header(Str name, bool is_started, Location at) {
    core::check(!is_started, "a header is set after sending the response", at);
    core::check(is_token(name), "the name of the header is not valid", at);
    for (Str own : {Str("Connection"), Str("Content-Length"), Str("Transfer-Encoding"), Str("Date"),
                    Str("Keep-Alive"), Str("Trailer"), Str("Upgrade")})
        core::check(!is_same(name, own), "the server sends this header itself", at);
}

void ServerResponse::add_header(Str name, Str value, Location at) {
    check_header(name, state_.is_started, at);
    append_header(state_.headers, name, value);
}

void ServerResponse::set_header(Str name, Str value, Location at) {
    check_header(name, state_.is_started, at);
    String others;
    for (Str line : text::lines(state_.headers)) {
        if (is_same(text::split_once(line, ":")->before, name))
            continue;
        others.append(line);
        others.append("\r\n");
    }
    append_header(others, name, value);
    state_.headers = core::move(others);
}

io::Result<void> ServerResponse::send(Str type, Span<const u8> body, Location at) {
    (void)start(type, body.size(), at).write_all(body);
    return state_.flush();
}

io::Result<void> ServerResponse::send_error(u16 error, Location at) {
    status = error;
    return send("text/plain; charset=utf-8", fmt::format("{} {}\n", error, status_text(error)), at);
}

io::Result<void> ServerResponse::redirect(Str location, u16 how, Location at) {
    core::check(how >= 300 && how <= 399, "the status of a redirection is not from 300 to 399", at);
    set_header("Location", location, at);
    status = how;
    return send("text/plain; charset=utf-8", text::concat(location, "\n"), at);
}

io::Writer& ServerResponse::start(Str type, Option<u64> size, Location at) {
    if (!state_.is_started)  // otherwise `begin` has a better message
        set_header("Content-Type", type, at);
    state_.begin(status, size, at);
    return state_;
}

// The only one that can make a ServerResponse.
class Exchange {
public:
    // Refuses a request that could not be understood.
    static void refuse(io::Writer& output, u16 status) {
        ServerResponse::State state(output, nullptr, nullptr, nullptr);
        ServerResponse response(state);
        (void)response.send_error(status);
    }
    // Returns nothing if there can be another request.
    static Option<Ending> answer(Input& input, io::Writer& output, Incoming head, Handler handler,
                                 const ServerOptions& options, const Origin& origin,
                                 const Watcher& watcher) {
        if (!head.is_chunked && head.size > options.body_limit) {
            refuse(output, 413);
            return Ending::unread;
        }
        RequestBody body(input, output, head, options.body_limit);
        ServerResponse::State state(output, &head, &body, &watcher);
        ServerResponse response(state);
        ServerRequest request{.method = head.method.clone(),
                              .path = core::move(head.path),
                              .target = core::move(head.target),
                              .host = core::move(head.host),
                              .headers = core::move(head.headers),
                              .remote = origin.remote,
                              .body_size = head.is_chunked ? Option<u64>() : Option<u64>(head.size),
                              .body = body,
                              .is_secure = origin.is_secure};
        handler(request, response);
        if (!state.is_started && !state.is_canceled) {
            if (body.problem() != 0)
                (void)response.send_error(body.problem());
            else
                state.begin(response.status, u64(0), Location::here());
        }
        if (!state.finish())
            return Ending::broken;
        if (!state.keeps_connection() || !body.skip())
            return body.is_finished() ? Ending::done : Ending::unread;
        return core::none;
    }
};

void serve(io::Reader& input, io::Writer& output, Handler handler, const ServerOptions& options) {
    class Nobody : public Watcher {
    } nobody;
    (void)serve_all(input, output, handler, options, {{net::IpAddress::any_v4(), 0}, false}, nobody);
    (void)output.flush();
}

}  // namespace http

void refuse_request(io::Writer& output, u16 status) { http::Exchange::refuse(output, status); }

Ending serve_all(io::Reader& source, io::Writer& target, http::Handler handler,
                 const ServerOptions& options, const Origin& origin, Watcher& watcher) {
    Input input(source);
    io::BufferedWriter output(target);
    auto refuse = [&](u16 status) {
        http::Exchange::refuse(output, status);
        return Ending::unread;
    };
    for (;;) {
        if (input.data().is_empty()) {
            if (!watcher.start_idle())
                return Ending::done;
            auto has_more = input.fill(options.head_limit);
            if (!has_more || !*has_more)
                return Ending::done;
        }
        watcher.start_head();
        usize checked = 0;
        Option<usize> size;
        for (;;) {
            // Some old clients send an empty line after a body.
            while (checked == 0 && input.data().size() >= 2 && input.data()[0] == '\r' &&
                   input.data()[1] == '\n')
                input.skip(2);
            size = find_end_of_head(input.data(), checked);
            if (size || input.data().size() >= options.head_limit)
                break;
            auto has_more = input.fill(options.head_limit);
            if (!has_more)
                return has_more.error().is(io::ErrorKind::timed_out) ? refuse(408) : Ending::broken;
            if (!*has_more)
                return input.data().is_empty() ? Ending::done : refuse(400);
        }
        if (!size || *size > options.head_limit)
            return refuse(431);
        auto head = parse_head(input.data().slice(0, *size));
        input.skip(*size);
        if (!head)
            return refuse(head.error());
        watcher.start_transfer();
        if (auto ending = http::Exchange::answer(input, output, *core::move(head), handler, options,
                                                 origin, watcher))
            return *ending;
    }
}
