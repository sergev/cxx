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
    Option<u64> size;
    String location;
    Vec<Response::Header> headers;
};

static Error invalid(Str reason) {
    return {ErrorKind::protocol, text::concat("the answer of the server is not valid: ", reason)};
}

static bool is_same(Str a, Str b) {
    return text::is_same_ignoring_ascii_case(a, b);
}

// Sends a request, and reads the first part of the answer.
Result<Client::Head> Client::ask(const Url& url, Str headers) {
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
    String request = fmt::format("GET {}{} HTTP/1.1\r\nHost: {}\r\n{}",
                                 is_forwarded ? text::concat("http://", url.authority()) : String(),
                                 url.path, url.authority(), headers);
    if (is_forwarded && !(*proxy)->authorization.is_empty())
        request.append(fmt::format("Proxy-Authorization: {}\r\n", (*proxy)->authorization));
    request.append("\r\n");

    String target = text::concat(url.is_secure ? Str("https://") : Str("http://"), url.authority());
    bool is_old = connection_ && connected_to_ == target && !(*connection_)->has_rest();
    Str line;
    for (;; is_old = false) {
        if (!is_old) {
            connection_ = core::none;
            const Limits limits{options_.connect_timeout, options_.progress_timeout,
                                options_.progress_bytes};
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
        auto sent = connection.send(request);
        auto first = sent ? connection.read_line() : Result<Str>(core::move(sent).error());
        if (first) {
            line = *first;
            break;
        }
        // The server may have ended an old connection in the meantime.
        if (!is_old || connection.has_answer())
            return core::move(first).error();
    }

    Connection& connection = **connection_;
    for (int i = 0; i < most_interim; i++) {
        auto status = parse_status(line);
        if (!status)
            return invalid("it has no status");
        Head head;
        head.status = status->status;
        head.keeps_connection = status->is_11;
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
            if (head.status == 204 || head.status == 304) {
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
    u64 total = 0;
    auto too_large = [] { return Error{ErrorKind::too_large, String("the file is too large")}; };
    // Copies so many bytes, or everything up to the end.
    auto copy = [&](Option<u64> size) -> Result<void> {
        if (size && *size > limit - total)
            return too_large();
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
            if (data->size() > limit - total)
                return too_large();
            if (auto r = output.write_all(*data); !r)
                return Error{ErrorKind::output, fmt::format("cannot write the file: {}", r.error())};
            total += data->size();
            rest -= data->size();
        }
        return {};
    };
    if (!head.is_chunked) {
        if (auto r = copy(head.size); !r)
            return core::move(r).error();
        return total;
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
            return total;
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

// The lines for the headers of a request. Without `secrets`, leaves out what is only for the first server.
static Result<String> header_lines(const Request& request, Str user_agent, bool secrets) {
    String result;
    bool has_agent = false, has_accept = false;
    for (const Request::Header& header : request.headers) {
        auto is = [&](std::initializer_list<Str> names) {
            for (Str name : names)
                if (is_same(header.name, name))
                    return true;
            return false;
        };
        bool is_valid = !header.name.is_empty();
        for (char c : header.name)
            is_valid &= (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                        text::contains("!#$%&'*+-.^_`|~", Str(&c, 1));
        // The end of a line would start another header.
        for (char c : header.value)
            is_valid &= (static_cast<u8>(c) >= 0x20 && c != 0x7f) || c == '\t';
        if (!is_valid)
            return Error{ErrorKind::invalid_header, String("a header of the request is not valid")};
        if (is({"Host", "Connection", "Content-Length", "Transfer-Encoding", "Proxy-Authorization",
                "Proxy-Connection", "Keep-Alive", "TE", "Trailer", "Upgrade", "Expect"}))
            return Error{ErrorKind::invalid_header,
                         fmt::format("the header '{}' cannot be changed", header.name)};
        if (!secrets && is({"Authorization", "Cookie"}))
            continue;
        has_agent |= is({"User-Agent"});
        has_accept |= is({"Accept"});
        fmt::append(result, "{}: {}\r\n", header.name, header.value);
    }
    if (!has_agent)
        fmt::append(result, "User-Agent: {}\r\n", user_agent);
    if (!has_accept)
        result.append("Accept: */*\r\n");
    return result;
}

// Gets a file, or tells where it is now.
Result<Response> Client::get_one(const Url& url, Str headers, io::Writer& output,
                                 core::FunctionRef<bool(const Response&)> accept, String& location) {
    auto head = ask(url, headers);
    if (!head) {
        connection_ = core::none;
        return core::move(head).error();
    }
    const u16 status = head->status;
    const bool is_elsewhere = (status == 301 || status == 302 || status == 303 || status == 307 ||
                               status == 308) && !head->location.is_empty();
    Response response{.status = status,
                      .url = url.to_string(),
                      .expected_size = head->is_chunked ? Option<u64>() : head->size,
                      .headers = core::move(head->headers)};
    if (!is_elsewhere && !accept(response)) {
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

Result<Response> Client::get(const Request& request, io::Writer& output) {
    return get(request, output, [](const Response&) { return true; });
}

Result<Response> Client::get(const Request& request, io::Writer& output,
                             core::FunctionRef<bool(const Response&)> accept) {
    auto url = Url::parse(request.url);
    if (!url)
        return core::move(url).error();
    auto headers = header_lines(request, options_.user_agent, true);
    if (!headers)
        return core::move(headers).error();
    for (i32 i = 0;; i++) {
        String location;
        auto response = get_one(*url, *headers, output, accept, location);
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
            headers = header_lines(request, options_.user_agent, false);
        url = core::move(next);
    }
}

}  // namespace http
