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
};

static Error invalid(Str reason) {
    return {ErrorKind::protocol, text::concat("the answer of the server is not valid: ", reason)};
}

static bool is_same(Str a, Str b) {
    return x509::is_same_ignoring_case(core::bytes_of(a), core::bytes_of(b));
}

// Sends a request, and reads the first part of the answer.
Result<Client::Head> Client::ask(const Url& url) {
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
    String request = fmt::format("GET {}{} HTTP/1.1\r\nHost: {}\r\nUser-Agent: {}\r\nAccept: */*\r\n",
                                 is_forwarded ? text::concat("http://", url.authority()) : String(),
                                 url.path, url.authority(), options_.user_agent);
    if (is_forwarded && !(*proxy)->authorization.is_empty())
        request.append(fmt::format("Proxy-Authorization: {}\r\n", (*proxy)->authorization));
    request.append("\r\n");

    String target = text::concat(url.is_secure ? Str("https://") : Str("http://"), url.authority());
    bool is_old = connection_ && connected_to_ == target && !(*connection_)->has_rest();
    Str line;
    for (;; is_old = false) {
        if (!is_old) {
            connection_ = core::none;
            const Limits limits{options_.connect_timeout, options_.patience, options_.least_bytes};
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
                return Error{ErrorKind::lost, String("only a part of the file has arrived")};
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

// Gets a file, or tells where it is now.
Result<Response> Client::get_one(const Url& url, io::Writer& output, String& location) {
    auto head = ask(url);
    if (!head) {
        connection_ = core::none;
        return core::move(head).error();
    }
    const u16 status = head->status;
    const bool is_elsewhere = (status == 301 || status == 302 || status == 303 || status == 307 ||
                               status == 308) && !head->location.is_empty();
    Nowhere nowhere;
    auto size = is_elsewhere ? read_body(*head, nowhere, largest_useless)
                             : read_body(*head, output, options_.limit);
    if (!size || !head->keeps_connection)
        connection_ = core::none;
    if (!size && !is_elsewhere)
        return core::move(size).error();
    if (is_elsewhere)
        location = core::move(head->location);
    return Response{status, url.to_string(), is_elsewhere ? 0 : *size};
}

Result<Response> Client::get(Str address, io::Writer& output) {
    auto url = Url::parse(address);
    if (!url)
        return core::move(url).error();
    for (i32 i = 0;; i++) {
        String location;
        auto response = get_one(*url, output, location);
        if (!response || location.is_empty())
            return response;
        if (i >= options_.redirections)
            return Error{ErrorKind::redirection,
                         fmt::format("the server redirects more than {} times", options_.redirections)};
        auto next = url->resolve(location);
        if (!next)
            return Error{ErrorKind::redirection,
                         fmt::format("the server redirects to a wrong place: {}", next.error())};
        if (url->is_secure && !next->is_secure)
            return Error{ErrorKind::redirection,
                         String("the server redirects to a place without a secure connection")};
        url = core::move(next);
    }
}

}  // namespace http
