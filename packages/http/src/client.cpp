module http;

import core;
import alloc;
import fmt;
import io;
import text;
import x509;

namespace http {

static constexpr u64 largest_useless = 65536;  // a page that says where the file is now
static constexpr int most_interim = 10;

Client::Client(const Options& options) : options_(options) {}
Client::Client(Client&& other) = default;
Client& Client::operator=(Client&& other) = default;
Client::~Client() = default;

// What the first part of an answer says.
struct Client::Head {
    u16 status = 0;
    bool is_chunked = false, keeps_connection = false;
    bool has_coding = false, is_compressed = false;
    Option<u64> size;           // of what follows
    Option<u64> expected_size;  // of the file
    String location;
    Vec<Response::Header> headers;
};

// A request without its first lines.
struct Client::Message {
    Str method;
    String headers;
    Span<const u8> body;
    bool accepts_gzip;
};

// Whether it makes no difference if the server gets it twice.
static bool is_repeatable(Str method) {
    for (Str name : std::initializer_list<Str>{"GET", "HEAD", "PUT", "DELETE", "OPTIONS", "TRACE"})
        if (method == name)
            return true;
    return false;
}

static Error invalid(Str reason) {
    return {ErrorKind::protocol, text::concat("the answer of the server is not valid: ", reason)};
}

static bool is_same(Str a, Str b) {
    return text::is_same_ignoring_ascii_case(a, b);
}

// Sends a request, and reads the first part of the answer.
Result<Client::Head> Client::ask(const Url& url, const Message& message) {
    auto proxy = find_proxy(url);
    if (!proxy)
        return core::move(proxy).error();
    if (url.is_secure && !options_.roots && !own_roots_) {
        auto roots = x509::Roots::load_system();
        if (!roots)
            return Error{ErrorKind::certificate, String(roots.error().message())};
        own_roots_ = *core::move(roots);
    }
    // To a proxy, a request without TLS has the whole address.
    const bool is_forwarded = *proxy && !url.is_secure;
    String request = fmt::format("{} {}{} HTTP/1.1\r\nHost: {}\r\n{}", message.method,
                                 is_forwarded ? text::concat("http://", url.authority()) : String(),
                                 url.path, url.authority(), message.headers);
    if (is_forwarded && !(*proxy)->authorization.is_empty())
        request.append(fmt::format("Proxy-Authorization: {}\r\n", (*proxy)->authorization));
    request.append("\r\n");

    String target = text::concat(url.is_secure ? Str("https://") : Str("http://"), url.authority());
    bool is_old = connection_ && connected_to_ == target && (*connection_)->is_reusable();
    Str line;
    bool is_early = false;
    for (;; is_old = false) {
        if (!is_old) {
            connection_ = core::none;
            const Limits limits{options_.connect_timeout, options_.progress_timeout,
                                options_.progress_bytes, options_.stop};
            auto opened = Connection::open(url, *proxy,
                                           options_.roots ? options_.roots : own_roots_ ? &*own_roots_ : nullptr,
                                           limits);
            if (!opened)
                return core::move(opened).error();
            connection_ = *core::move(opened);
            connected_to_ = target.clone();
        }
        Connection& connection = **connection_;
        connection.start_transfer();
        connection.start_lines();
        auto sent = connection.send(request, message.body);
        connection.start_transfer();  // the server gets the whole time for its answer
        auto first = sent || (!message.body.is_empty() && sent.error().kind != ErrorKind::timed_out)
                         ? connection.read_line() : Result<Str>(sent.error().clone());
        if (first) {
            // The server may refuse a large body without reading it, and say why.
            is_early = !sent;
            line = *first;
            break;
        }
        if (!sent)
            first = core::move(sent).error();
        // The server may have ended an old connection in the meantime.
        if (!is_old || connection.has_answer() || !is_repeatable(message.method))
            return core::move(first).error();
    }

    Connection& connection = **connection_;
    for (int i = 0; i < most_interim; i++) {
        auto status = parse_status(line);
        if (!status)
            return invalid("it has no status");
        Head head;
        head.status = status->status;
        head.keeps_connection = status->is_11 && !is_early;
        bool has_coding = false;
        for (;;) {
            auto next = connection.read_line();
            if (!next)
                return core::move(next).error();
            if (next->is_empty())
                break;
            auto header = text::split_once(*next, ":");
            if (!header || header->before.is_empty() || text::contains(header->before, " ") ||
                text::contains(header->before, "\t"))
                return invalid("a header has a wrong form");
            Str value = text::trim(header->after);
            head.headers.push({String::from_utf8_lossy(core::bytes_of(header->before)),
                               String::from_utf8_lossy(core::bytes_of(value))});
            if (is_same(header->before, "content-length")) {
                auto size = parse_number(value, 10);
                if (!size || (head.size && *head.size != *size))
                    return invalid("the size is not a number");
                head.size = *size;
            } else if (is_same(header->before, "transfer-encoding")) {
                if (has_coding || !is_same(value, "chunked"))
                    return invalid("the file is encoded in an unknown way");
                has_coding = head.is_chunked = true;
            } else if (is_same(header->before, "connection")) {
                for (Str option : text::split(value, ","))
                    if (is_same(text::trim(option), "close"))
                        head.keeps_connection = false;
            } else if (is_same(header->before, "content-encoding")) {
                if (value.is_empty() || is_same(value, "identity"))
                    continue;
                head.is_compressed = !head.has_coding && (is_same(value, "gzip") || is_same(value, "x-gzip"));
                head.has_coding = true;
            } else if (is_same(header->before, "location")) {
                head.location = String::from_utf8_lossy(core::bytes_of(value));
            }
        }
        if (head.status == 101)
            return invalid("the server changes the protocol");
        if (head.status >= 200) {
            if (head.is_chunked && head.size) {  // one of them is wrong
                head.size = core::none;
                head.keeps_connection = false;
            }
            if (head.status == 204 || head.status == 304)
                head.size = 0;
            if (!head.is_chunked)
                head.expected_size = head.size;
            if (head.status == 204 || head.status == 304 || message.method == "HEAD") {
                head.is_chunked = false;
                head.size = 0;
            }
            if (!head.is_chunked && !head.size)
                head.keeps_connection = false;  // the end of the file is the end of the connection
            return head;
        }
        // Something like "100 Continue" comes before the real answer.
        auto next = connection.read_line();
        if (!next)
            return core::move(next).error();
        line = *next;
    }
    return invalid("the real answer never comes");
}

// Returns the size.
Result<u64> Client::read_body(const Head& head, io::Writer& output, u64 limit) {
    Connection& connection = **connection_;
    Body body(output, limit, head.is_compressed);
    // Copies so many bytes, or everything up to the end.
    auto copy = [&](Option<u64> size) -> Result<void> {
        if (size && *size > body.space())
            return Body::too_large();
        u64 rest = size.value_or(core::max_of<u64>);
        while (rest > 0) {
            auto data = connection.read_some(rest);
            if (!data)
                return core::move(data).error();
            if (data->is_empty()) {
                if (!size)
                    return {};
                return Error{ErrorKind::connection_lost,
                             String("only a part of the file has arrived")};
            }
            if (data->size() > body.space())
                return Body::too_large();
            if (auto r = body.write(*data); !r)
                return r;
            rest -= data->size();
        }
        return {};
    };
    auto finish = [&]() -> Result<u64> {
        if (auto r = body.finish(); !r)
            return core::move(r).error();
        return body.size();
    };
    if (!head.is_chunked) {
        if (auto r = copy(head.size); !r)
            return core::move(r).error();
        return finish();
    }
    for (;;) {
        connection.start_lines();
        auto line = connection.read_line();
        if (!line)
            return core::move(line).error();
        auto size = parse_number(text::trim(line->slice(0, text::position_of(*line, ";").value_or(line->size()))), 16);
        if (!size)
            return invalid("a part has no size");
        if (*size == 0)
            break;
        if (auto r = copy(*size); !r)
            return core::move(r).error();
        auto end = connection.read_line();
        if (!end)
            return core::move(end).error();
        if (!end->is_empty())
            return invalid("a part has a wrong size");
    }
    for (;;) {  // more headers, which nobody needs
        auto line = connection.read_line();
        if (!line)
            return core::move(line).error();
        if (line->is_empty())
            return finish();
    }
}

// Accepts everything.
class Nowhere : public io::Writer {
public:
    io::Result<usize> write(Span<const u8> data) override { return data.size(); }
};

Option<Str> Response::header(Str name) const {
    for (const Header& header : headers)
        if (is_same(header.name, name))
            return header.value.as_str();
    return core::none;
}

// Whether it is a word in the sense of HTTP, such as the name of a header.
static bool is_token(Str text) {
    for (char c : text)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              text::contains("!#$%&'*+-.^_`|~", Str(&c, 1))))
            return false;
    return !text.is_empty();
}

// Without `has_secrets`, leaves out what is only for the first server. Without `has_body`, asks
// with GET for the place to which a server redirects, instead of sending everything again.
Result<Client::Message> Client::make_message(const Request& request, bool has_secrets,
                                             bool has_body) const {
    if (!is_token(request.method) || is_same(request.method, "CONNECT"))
        return Error{ErrorKind::invalid_method, String("the method of the request is not valid")};
    String headers;
    bool has_agent = false, has_accept = false, has_coding = false;
    for (const Request::Header& header : request.headers) {
        auto is = [&](std::initializer_list<Str> names) {
            for (Str name : names)
                if (is_same(header.name, name))
                    return true;
            return false;
        };
        bool is_valid = is_token(header.name);
        // The end of a line would start another header.
        for (char c : header.value)
            is_valid &= (static_cast<u8>(c) >= 0x20 && c != 0x7f) || c == '\t';
        if (!is_valid)
            return Error{ErrorKind::invalid_header, String("a header of the request is not valid")};
        if (is({"Host", "Connection", "Content-Length", "Transfer-Encoding", "Proxy-Authorization",
                "Proxy-Connection", "Keep-Alive", "TE", "Trailer", "Upgrade", "Expect"}))
            return Error{ErrorKind::invalid_header,
                         fmt::format("the header '{}' cannot be changed", header.name)};
        if (!has_secrets && is({"Authorization", "Cookie"}))
            continue;
        if (!has_body && is({"Content-Type", "Content-Encoding", "Content-Language",
                             "Content-Location", "Content-Disposition", "Content-Range"}))
            continue;
        has_agent |= is({"User-Agent"});
        has_accept |= is({"Accept"});
        has_coding |= is({"Accept-Encoding", "Range"});
        fmt::append(headers, "{}: {}\r\n", header.name, header.value);
    }
    if (!has_agent)
        fmt::append(headers, "User-Agent: {}\r\n", options_.user_agent);
    if (!has_accept)
        headers.append("Accept: */*\r\n");
    const bool accepts_gzip = options_.compression && !has_coding;
    if (accepts_gzip)
        headers.append("Accept-Encoding: gzip\r\n");
    const Str method = has_body ? request.method : "GET";
    const Span<const u8> body = has_body ? request.body : Span<const u8>();
    // Some servers refuse these methods if the size is missing.
    if (!body.is_empty() || method == "POST" || method == "PUT" || method == "PATCH")
        fmt::append(headers, "Content-Length: {}\r\n", body.size());
    return Message{method, core::move(headers), body, accepts_gzip};
}

// Gets an answer, or tells where to ask now.
Result<Response> Client::send_one(const Url& url, const Message& message, io::Writer& output,
                                  core::FunctionRef<bool(const Response&)> accept,
                                  String& location) {
    auto head = ask(url, message);
    if (!head) {
        connection_ = core::none;
        return core::move(head).error();
    }
    const u16 status = head->status;
    const bool is_elsewhere = (status == 301 || status == 302 || status == 303 || status == 307 ||
                               status == 308) && !head->location.is_empty();
    // Without being asked, a server calls a file compressed if it is stored like that.
    if (is_elsewhere || !message.accepts_gzip)
        head->has_coding = head->is_compressed = false;
    const bool is_empty = !head->is_chunked && head->size == 0u;
    if (head->has_coding && !head->is_compressed && !is_empty) {
        connection_ = core::none;
        return invalid("the file is compressed in an unknown way");
    }
    Response response{.status = status,
                      .url = url.to_string(),
                      .expected_size = head->has_coding ? Option<u64>() : head->expected_size,
                      .headers = core::move(head->headers)};
    if (!is_elsewhere && !accept(response)) {
        if (!is_empty || !head->keeps_connection)
            connection_ = core::none;  // the file is still on its way
        return response;
    }
    Nowhere nowhere;
    auto size = is_elsewhere ? read_body(*head, nowhere, largest_useless)
                             : read_body(*head, output, options_.size_limit);
    if (!size || !head->keeps_connection)
        connection_ = core::none;
    if (!size && !is_elsewhere)
        return core::move(size).error();
    if (is_elsewhere)
        location = core::move(head->location);
    else
        response.size = *size;
    return response;
}

static void check_get(const Request& request, Location at) {
    core::check(request.method == "GET" && request.body.is_empty(),
                "`get` is called for a request with another method or a body; use `send`", at);
}

Result<Response> Client::get(const Request& request, io::Writer& output, Location at) {
    check_get(request, at);
    return send(request, output);
}

Result<Response> Client::get(const Request& request, io::Writer& output,
                             core::FunctionRef<bool(const Response&)> accept, Location at) {
    check_get(request, at);
    return send(request, output, accept);
}

Result<Response> Client::send(const Request& request, io::Writer& output) {
    return send(request, output, [](const Response&) { return true; });
}

Result<Response> Client::send(const Request& request, io::Writer& output,
                              core::FunctionRef<bool(const Response&)> accept) {
    auto url = Url::parse(request.url);
    if (!url)
        return core::move(url).error();
    bool has_secrets = true, has_body = true;
    for (i32 i = 0;; i++) {
        auto message = make_message(request, has_secrets, has_body);
        if (!message)
            return core::move(message).error();
        String location;
        auto response = send_one(*url, *message, output, accept, location);
        if (!response || location.is_empty())
            return response;
        if (i >= options_.redirection_limit)
            return Error{ErrorKind::redirection,
                         fmt::format("the server redirects more than {} times",
                                     options_.redirection_limit)};
        auto next = url->resolve(location);
        if (!next)
            return Error{ErrorKind::redirection,
                         fmt::format("the server redirects to a wrong place: {}", next.error())};
        if (url->is_secure && !next->is_secure)
            return Error{ErrorKind::redirection,
                         String("the server redirects to a place without a secure connection")};
        if (url->is_secure != next->is_secure || url->host != next->host || url->port != next->port)
            has_secrets = false;
        const u16 status = response->status;
        if ((status == 303 && message->method != "HEAD") ||
            ((status == 301 || status == 302) && message->method == "POST"))
            has_body = false;
        url = core::move(next);
    }
}

}  // namespace http
