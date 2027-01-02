// A client and a server in the same program, without TLS. tests/interop.py has the rest.
import core;
import collections;
import fmt;
import http;
import io;
import net;
import sync;
import test;
import text;
import thread;
import time;
import zlib;

using collections::Vec;
using core::Option, core::Span, core::Str, core::u8, core::usize;
using http::ErrorKind;
using text::String;

namespace {

// Gives the next answer to each request. An answer can end with "CLOSE" or "WAIT". Keeps the requests.
class Server {
public:
    explicit Server(std::initializer_list<Str> answers)
        : listener_(listen()), answers_(answers), thread_(thread::spawn([this] { run(); })) {}

    String address(Str path) {
        return fmt::format("http://127.0.0.1:{}{}", listener_.local_address()->port, path);
    }
    // Waits until all answers were given.
    const Vec<String>& finish() {
        thread_.join();
        return requests;
    }
    Vec<String> requests;
    int connections = 0;

private:
    static net::TcpListener listen() {
        auto result = *net::TcpListener::bind({net::IpAddress::local_v4(), 0});
        result.set_timeout(time::seconds(5));
        return result;
    }
    void run() {
        usize next = 0;
        do {
            auto stream = listener_.accept();
            if (!stream)
                return;
            connections++;
            io::BufferedReader reader(*stream);
            while (next < answers_.size()) {
                String request, line;
                while (auto more = reader.read_line(line)) {
                    if (!*more || line.is_empty())
                        break;
                    request.append(line);
                    request.push('\n');
                }
                if (request.is_empty())
                    break;
                if (auto size = text::split_once(request, "\nContent-Length: ")) {
                    Str number = text::split_once(size->after, "\n")->before;
                    Vec<u8> body = Vec<u8>::filled(*text::parse<usize>(number), 0);
                    (void)reader.read_exact(body);
                    request.append(String::from_utf8_lossy(body));
                }
                requests.push(core::move(request));
                Str answer = answers_[next++];
                bool closes = false;
                if (auto rest = text::strip_suffix(answer, "CLOSE")) {
                    answer = *rest;
                    closes = true;
                }
                if (auto rest = text::strip_suffix(answer, "WAIT")) {
                    (void)stream->write_text(*rest);
                    u8 nothing[1];
                    (void)stream->read(nothing);  // until the client has lost its patience
                    break;
                }
                (void)stream->write_text(answer);
                if (closes)
                    break;
            }
        } while (next < answers_.size());
    }

    net::TcpListener listener_;
    Vec<Str> answers_;
    thread::Thread<void> thread_;
};

// Takes at most some bytes.
class Full : public io::Writer {
public:
    io::Result<usize> write(core::Span<const u8>) override { return io::Error::invalid_data(); }
};

}  // namespace

// A short patience is only for servers that say nothing: others can be slow on a busy computer.
static http::Options options(bool is_impatient = false) {
    http::Options result;
    result.size_limit = 100;
    result.progress_timeout = is_impatient ? time::milliseconds(200) : time::seconds(20);
    result.progress_bytes = 50;
    return result;
}

static String repeat(Str part, int count) {
    String result;
    for (int i = 0; i < count; i++)
        result.append(part);
    return result;
}

// Gets one file, and returns it, or the error.
static String get(std::initializer_list<Str> answers, ErrorKind* kind = nullptr) {
    Server server(answers);
    http::Client client(options(text::ends_with(*answers.begin(), "WAIT")));
    String file;
    io::StringWriter writer(file);
    auto response = client.get(server.address("/a"), writer);
    server.finish();
    if (!response) {
        if (kind)
            *kind = response.error().kind;
        return text::concat("error: ", response.error().message());
    }
    test::equal(response->size, file.size());
    return fmt::format("{} {}", response->status, file);
}

static test::Case answers{"answers", [] {
    test::equal(get({"HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhello"}), "200 hello");
    test::equal(get({"HTTP/1.1 200\r\ncontent-length:5\r\n\r\nhello"}), "200 hello");
    test::equal(get({"HTTP/1.1 200 OK\nContent-Length:  5 \n\nhello"}), "200 hello");
    test::equal(get({"HTTP/1.0 200 OK\r\n\r\nhelloCLOSE"}), "200 hello");
    test::equal(get({"HTTP/1.1 200 OK\r\n\r\nCLOSE"}), "200 ");
    test::equal(get({"HTTP/1.1 404 Not Found\r\nContent-Length: 2\r\n\r\nno"}), "404 no");
    test::equal(get({"HTTP/1.1 204 No Content\r\n\r\n"}), "204 ");
    test::equal(get({"HTTP/1.1 200 OK\r\nTransfer-Encoding: Chunked\r\n\r\n"
                     "5\r\nhello\r\n0006;x=y\r\n world\r\n0\r\nA: b\r\n\r\n"}), "200 hello world");
    test::equal(get({"HTTP/1.1 100 Continue\r\nA: b\r\n\r\nHTTP/1.1 103 Early\r\n\r\n"
                     "HTTP/1.1 200 OK\r\nContent-Length: 1\r\n\r\nx"}), "200 x");
}};

// The server says nothing more, and the client would wait for a long time.
static test::Case stop{"stop", [] {
    for (Str answer : {Str("HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\nhelloWAIT"), Str("WAIT")}) {
        Server server({answer});
        sync::Atomic<bool> stop;
        http::Client client({.progress_timeout = time::seconds(60), .stop = &stop});
        auto other = thread::spawn([&] {
            time::sleep(time::milliseconds(30));
            stop.store(true);
        });
        auto start = time::Instant::now();
        String file;
        io::StringWriter writer(file);
        test::check(client.get(server.address("/a"), writer).error().kind == ErrorKind::canceled);
        test::check(start.elapsed() < time::seconds(4));
        server.finish();
        test::check(client.get("http://127.0.0.1:1/", writer).error().kind == ErrorKind::canceled);
    }
}};

static test::Case wrong{"wrong answers", [] {
    struct {
        Str answer;
        ErrorKind kind;
    } cases[] = {
        {"SSH-2.0-x\r\n\r\n", ErrorKind::protocol},
        {"HTTP/2 200 OK\r\n\r\n", ErrorKind::protocol},
        {"HTTP/1.1 20 OK\r\n\r\n", ErrorKind::protocol},
        {"HTTP/1.1 2000 OK\r\n\r\n", ErrorKind::protocol},
        {"HTTP/1.1 +20 OK\r\n\r\n", ErrorKind::protocol},
        {"HTTP/1.1 200 OK\r\nno header\r\n\r\n", ErrorKind::protocol},
        {"HTTP/1.1 200 OK\r\nA : b\r\n\r\n", ErrorKind::protocol},
        {"HTTP/1.1 200 OK\r\nA: b\r\n c: d\r\n\r\n", ErrorKind::protocol},
        {"HTTP/1.1 200 OK\r\nContent-Length: -1\r\n\r\n", ErrorKind::protocol},
        {"HTTP/1.1 200 OK\r\nContent-Length: +1\r\n\r\nx", ErrorKind::protocol},
        {"HTTP/1.1 200 OK\r\nContent-Length: 1, 1\r\n\r\nx", ErrorKind::protocol},
        {"HTTP/1.1 200 OK\r\nContent-Length: 1\r\nContent-Length: 2\r\n\r\nxx", ErrorKind::protocol},
        {"HTTP/1.1 200 OK\r\nContent-Length: 99999999999999999999\r\n\r\n", ErrorKind::protocol},
        {"HTTP/1.1 200 OK\r\nTransfer-Encoding: gzip, chunked\r\n\r\n", ErrorKind::protocol},
        {"HTTP/1.1 101 Switching\r\n\r\n", ErrorKind::protocol},
        {"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nx\r\n", ErrorKind::protocol},
        {"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n-1\r\n", ErrorKind::protocol},
        {"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n1\r\nabc\r\n", ErrorKind::protocol},
        {"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nffffffffffffffff\r\n", ErrorKind::too_large},
        {"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhello\r\nCLOSE", ErrorKind::connection_lost},
        {"HTTP/1.1 200 OK\r\nContent-Length: 101\r\n\r\n", ErrorKind::too_large},
        {"HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\nhelloCLOSE", ErrorKind::connection_lost},
        {"HTTP/1.1 200 OK\r\nContent-Le" "CLOSE", ErrorKind::connection_lost},
        {"CLOSE", ErrorKind::connection_lost},
        {"HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\nhelloWAIT", ErrorKind::timed_out},
        {"WAIT", ErrorKind::timed_out},
    };
    for (auto& [answer, kind] : cases) {
        ErrorKind found = ErrorKind::output;
        String result = get({answer}, &found);
        if (!text::starts_with(result, "error: ") || found != kind)
            test::fail(fmt::format("{}: {}", answer, result));
    }
    ErrorKind kind{};
    String large = text::concat("HTTP/1.0 200 OK\r\n\r\n", repeat("x", 101), "CLOSE");
    (void)get({large}, &kind);
    test::check(kind == ErrorKind::too_large);
    String long_line = text::concat("HTTP/1.1 200 OK\r\nA: ", repeat("x", 20000), "\r\n\r\nCLOSE");
    (void)get({long_line}, &kind);
    test::check(kind == ErrorKind::protocol);
    String headers = text::concat("HTTP/1.1 200 OK\r\n", repeat("Abc: def\r\n", 10000), "\r\nCLOSE");
    (void)get({headers}, &kind);
    test::check(kind == ErrorKind::protocol);
}};

static test::Case redirections{"redirections", [] {
    Server server{"HTTP/1.1 302 Found\r\nLocation: /b?c\r\nContent-Length: 4\r\n\r\ngone",
                  "HTTP/1.1 308 Moved\r\nLocation: ../d\r\n\r\nCLOSE",
                  "HTTP/1.1 200 OK\r\nContent-Length: 1\r\n\r\nx"};
    http::Client client;
    String file;
    io::StringWriter writer(file);
    auto response = client.get(server.address("/a"), writer);
    test::equal(response->url, server.address("/d"));
    test::equal(file, "x");
    const auto& requests = server.finish();
    test::check(text::starts_with(requests[0], "GET /a HTTP/1.1\nHost: 127.0.0.1:"));
    test::check(text::starts_with(requests[1], "GET /b?c HTTP/1.1\n"));
    test::check(text::starts_with(requests[2], "GET /d HTTP/1.1\n"));
    test::equal(server.connections, 2);

    Str again = "HTTP/1.1 302 Found\r\nLocation: /a\r\nContent-Length: 0\r\n\r\n";
    ErrorKind kind{};
    test::equal(get({again, again, again, again, again, again}, &kind),
                "error: the server redirects more than 5 times");
    test::check(kind == ErrorKind::redirection);
    (void)get({"HTTP/1.1 302 Found\r\nLocation: file:///etc/passwd\r\nContent-Length: 0\r\n\r\n"}, &kind);
    test::check(kind == ErrorKind::redirection);
    // Without a place, it is an ordinary answer.
    test::equal(get({"HTTP/1.1 302 Found\r\nContent-Length: 1\r\n\r\nx"}), "302 x");
}};

static test::Case headers{"headers", [] {
    Server server{"HTTP/1.1 206 Partial\r\nContent-Length: 2\r\nETag: \"a\"\r\nX: 1\r\nx: 2\r\n\r\nlo",
                  "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n1\r\nx\r\n0\r\n\r\n"};
    http::Client client;
    String file, address = server.address("/a");
    io::StringWriter writer(file);
    const http::Request::Header list[] = {{"Range", "bytes=3-"}, {"user-agent", "me"}};
    auto response = *client.get({.url = address, .headers = list}, writer);
    test::equal(file, "lo");
    test::equal(response.status, 206);
    test::check(response.expected_size == 2u && response.size == 2);
    test::equal(response.headers.size(), 4u);
    test::equal(*response.header("etag"), "\"a\"");
    test::equal(*response.header("X"), "1");
    test::check(!response.header("Y"));
    test::check(!client.get(address, writer)->expected_size);

    const auto& requests = server.finish();
    test::check(text::ends_with(requests[0], "\nRange: bytes=3-\nuser-agent: me\nAccept: */*\n"));
    test::check(text::contains(requests[1], "\nUser-Agent: cxx-http/0.1\nAccept: */*\n"));

    for (auto [name, value] : std::initializer_list<Str[2]>{
             {"", "x"}, {"A B", "x"}, {"A:", "x"}, {"A", "x\r\nB: c"}, {"A\n", "x"}, {"host", "x"},
             {"Content-Length", "5"}}) {
        const http::Request::Header wrong[] = {{name, value}};
        auto r = client.get({.url = address, .headers = wrong}, writer);
        test::check(!r && r.error().kind == ErrorKind::invalid_header);
    }
}};

static test::Case accepting{"a look at the response before the file", [] {
    Server server{"HTTP/1.1 302 Found\r\nLocation: /b\r\nContent-Length: 4\r\n\r\ngone",
                  "HTTP/1.1 404 Not Found\r\nContent-Length: 50\r\n\r\nCLOSE",
                  "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok"};
    http::Client client;
    String file, address = server.address("/a");
    io::StringWriter writer(file);
    int calls = 0;
    auto is_good = [&](const http::Response& r) {
        calls++;
        test::check(r.size == 0 && r.expected_size && file.is_empty());
        return r.status == 200;
    };
    auto response = *client.get({address}, writer, is_good);
    test::equal(response.status, 404);
    test::equal(response.url, server.address("/b"));
    test::check(response.size == 0 && response.expected_size == 50u);
    test::equal(calls, 1);
    test::equal(client.get({address}, writer, is_good)->size, 2u);
    test::equal(file, "ok");
    server.finish();
}};

static test::Case secrets{"secrets are only for the first server", [] {
    Server other{"HTTP/1.1 200 OK\r\nContent-Length: 1\r\n\r\nx"};
    String moved = fmt::format("HTTP/1.1 302 Found\r\nLocation: {}\r\nContent-Length: 0\r\n\r\n",
                               other.address("/c"));
    Server server{"HTTP/1.1 302 Found\r\nLocation: /b\r\nContent-Length: 0\r\n\r\n", moved};
    http::Client client;
    String file, address = server.address("/a");
    io::StringWriter writer(file);
    const http::Request::Header list[] = {{"authorization", "x"}, {"Cookie", "y"}, {"A", "z"}};
    test::equal(client.get({.url = address, .headers = list}, writer)->status, 200);
    for (const String& request : server.finish())
        test::check(text::contains(request, "\nauthorization: x\nCookie: y\nA: z\n"));
    const String& last = other.finish()[0];
    test::check(text::contains(last, "\nA: z\n"));
    test::check(!text::contains(last, "ookie") && !text::contains(last, "uthorization"));
}};

static test::Case connections{"one connection for several files", [] {
    Str answer = "HTTP/1.1 200 OK\r\nContent-Length: 1\r\n\r\nx";
    Server server{answer, answer, "HTTP/1.1 200 OK\r\nConnection: a, Close\r\nContent-Length: 1\r\n\r\nx",
                  answer, "HTTP/1.1 200 OK\r\nContent-Length: 1\r\n\r\nxCLOSE", answer,
                  "HTTP/1.1 200 OK\r\nContent-Length: 1\r\n\r\nxmoreCLOSE", answer};
    http::Client client;
    String file;
    io::StringWriter writer(file);
    for (int i = 0; i < 8; i++) {
        auto response = client.get(server.address("/"), writer);
        test::check(bool(response));
        // Time for the server to end the connection
        time::sleep(time::milliseconds(20));
    }
    test::equal(file, "xxxxxxxx");
    test::equal(server.finish().size(), 8);
    test::equal(server.connections, 4);
}};

static test::Case failures{"no connection", [] {
    http::Client client;
    String file;
    io::StringWriter writer(file);
    core::u16 port;
    {
        auto listener = *net::TcpListener::bind({net::IpAddress::local_v4(), 0});
        port = listener.local_address()->port;
    }
    auto response = client.get(fmt::format("http://127.0.0.1:{}/", port), writer);
    test::check(!response && response.error().kind == ErrorKind::no_connection);
    test::equal(response.error().message(), "no connection to '127.0.0.1': connection refused");
    test::check(client.get("nonsense", writer).error().kind == ErrorKind::invalid_url);

    Server server{"HTTP/1.1 200 OK\r\nContent-Length: 1\r\n\r\nx"};
    Full full;
    test::check(client.get(server.address("/"), full).error().kind == ErrorKind::output);
}};

static test::Case methods{"methods and bodies", [] {
    Str empty = "HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n";
    Server server{"HTTP/1.1 201 Created\r\nContent-Length: 2\r\n\r\nok",
                  "HTTP/1.1 200 OK\r\nContent-Length: 1000\r\n\r\n",
                  "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n", empty, empty, empty, empty};
    http::Client client(options());
    String file, address = server.address("/a");
    io::StringWriter writer(file);
    const http::Request::Header list[] = {{"Content-Type", "text/plain"}};
    auto response = client.send(
        {.url = address, .headers = list, .method = "POST", .body = core::bytes_of("a\n\nb")}, writer);
    test::equal(response->status, 201);
    test::equal(file, "ok");
    // The size is that of the file, which does not come, so that it can be over the limit.
    response = client.send({.url = address, .method = "HEAD"}, writer);
    test::check(response->expected_size == 1000u && response->size == 0);
    // The connection is still good, also if nobody wants the answer.
    response = client.send({.url = address, .method = "HEAD"}, writer,
                           [](const http::Response&) { return false; });
    test::check(!response->expected_size);
    for (Str method : std::initializer_list<Str>{"PUT", "DELETE", "x-Own"})
        test::equal(client.send({.url = address, .method = method}, writer)->status, 200);
    const String large = repeat("0123456789", 300000);
    test::equal(client.send({.url = address, .method = "PATCH", .body = core::bytes_of(large)},
                            writer)->status, 200);
    const auto& requests = server.finish();
    test::equal(server.connections, 1);
    test::check(text::starts_with(requests[0], "POST /a HTTP/1.1\n"));
    test::check(text::ends_with(requests[0], "\nContent-Type: text/plain\nUser-Agent: cxx-http/0.1\n"
                                             "Accept: */*\nContent-Length: 4\na\n\nb"));
    test::check(text::starts_with(requests[1], "HEAD /a HTTP/1.1\n"));
    test::check(text::contains(requests[3], "\nContent-Length: 0\n"));
    test::check(text::starts_with(requests[4], "DELETE "));
    test::check(!text::contains(requests[4], "Content-Length"));
    test::check(text::starts_with(requests[5], "x-Own "));
    test::check(text::ends_with(requests[6], text::concat("\nContent-Length: 3000000\n", large)));

    for (Str method : std::initializer_list<Str>{"", "A B", "GET\r\n", "CONNECT", "connect"}) {
        auto r = client.send({.url = address, .method = method}, writer);
        test::check(!r && r.error().kind == ErrorKind::invalid_method);
    }
    test::panics([&] { (void)client.get({.url = address, .method = "PUT"}, writer); });
    test::panics([&] { (void)client.get({.url = address, .body = core::bytes_of("x")}, writer); });
}};

static test::Case redirected{"redirections of other methods", [] {
    struct {
        int status;
        Str method, next;
        bool has_body;
    } cases[] = {
        {301, "POST", "GET", false}, {302, "POST", "GET", false},  {303, "POST", "GET", false},
        {307, "POST", "POST", true}, {308, "POST", "POST", true},  {301, "PUT", "PUT", true},
        {302, "PUT", "PUT", true},   {303, "PUT", "GET", false},   {303, "HEAD", "HEAD", true},
        {302, "HEAD", "HEAD", true}, {302, "PATCH", "PATCH", true},
    };
    for (auto& [status, method, next, has_body] : cases) {
        String moved = fmt::format("HTTP/1.1 {} Moved\r\nLocation: /b\r\nContent-Length: 0\r\n\r\n", status);
        Server server{moved, moved, "HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n"};
        http::Client client;
        String file;
        io::StringWriter writer(file);
        const http::Request::Header list[] = {{"content-type", "a/b"}, {"A", "b"}};
        test::equal(client.send({.url = server.address("/a"), .headers = list, .method = method,
                                 .body = core::bytes_of("body")}, writer)->status, 200);
        const auto& requests = server.finish();
        for (usize i : {1, 2}) {
            test::check(text::starts_with(requests[i], text::concat(next, " /b ")));
            test::check(text::contains(requests[i], "\nA: b\n"));
            test::equal(text::ends_with(requests[i], "\nContent-Length: 4\nbody"), has_body);
            test::equal(text::contains(requests[i], "ontent-"), has_body);
            test::equal(text::contains(requests[i], "content-type"), has_body);
        }
    }
}};

static test::Case repeating{"what is sent again", [] {
    Str answer = "HTTP/1.1 200 OK\r\nContent-Length: 1\r\n\r\nx";
    Str last = "HTTP/1.1 200 OK\r\nContent-Length: 1\r\n\r\nxCLOSE";
    // The server has ended the connection before the request, so a new one is made at once.
    {
        Server server{last, answer};
        http::Client client;
        String file;
        io::StringWriter writer(file);
        for (int i = 0; i < 2; i++) {
            test::check(bool(client.send({.url = server.address("/"), .method = "POST"}, writer)));
            time::sleep(time::milliseconds(20));
        }
        test::equal(server.finish().size(), 2u);
        test::equal(server.connections, 2);
    }
    // It ends the connection after the request. Who knows what it has done?
    for (bool is_repeatable : {false, true}) {
        Server server{answer, "CLOSE", answer};
        http::Client client;
        String file;
        io::StringWriter writer(file);
        const String address = server.address("/");
        test::check(bool(client.get(address, writer)));
        auto response = client.send({.url = address, .method = is_repeatable ? Str("PUT") : Str("POST")}, writer);
        test::equal(bool(response), is_repeatable);
        if (!response) {
            test::check(response.error().kind == ErrorKind::connection_lost);
            test::check(bool(client.get(address, writer)));
        }
        test::equal(server.finish().size(), 3u);
    }
}};

// An answer with a body of any bytes.
static Vec<u8> answer_with(Str headers, Span<const u8> body, bool is_chunked = false) {
    Vec<u8> result;
    auto add = [&](Span<const u8> data) {
        for (u8 byte : data)
            result.push(byte);
    };
    add(core::bytes_of(Str("HTTP/1.1 200 OK\r\n")));
    add(core::bytes_of(headers));
    if (is_chunked) {  // one byte in each part
        add(core::bytes_of(Str("Transfer-Encoding: chunked\r\n\r\n")));
        for (u8 byte : body) {
            add(core::bytes_of(Str("1\r\n")));
            result.push(byte);
            add(core::bytes_of(Str("\r\n")));
        }
        add(core::bytes_of(Str("0\r\n\r\n")));
    } else {
        add(core::bytes_of(fmt::format("Content-Length: {}\r\n\r\n", body.size())));
        add(body);
    }
    return result;
}

static Str as_text(const Vec<u8>& bytes) {
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

static Vec<u8> gzip(Str text) {
    return zlib::compress(core::bytes_of(text), {.format = zlib::Format::gzip});
}

static test::Case compression{"compressed answers", [] {
    const String text = repeat("h\u00e9llo \U0001f600 ", 5000);
    const Vec<u8> packed = gzip(text), empty = gzip("");
    Vec<u8> twice = packed.clone();
    for (u8 byte : packed)
        twice.push(byte);
    struct {
        Vec<u8> answer;
        String file;
    } cases[] = {
        {answer_with("Content-Encoding: gzip\r\n", packed), text.clone()},
        {answer_with("content-encoding: X-GZIP\r\n", packed, true), text.clone()},
        {answer_with("Content-Encoding: gzip\r\n", twice), repeat(text, 2)},
        {answer_with("Content-Encoding: gzip\r\n", empty), String()},
        {answer_with("Content-Encoding: gzip\r\n", {}), String()},
        {answer_with("Content-Encoding: gzip\r\n", {}, true), String()},
        {answer_with("Content-Encoding: identity\r\n", core::bytes_of(text)), text.clone()},
        {answer_with("", core::bytes_of(text)), text.clone()},
    };
    for (auto& [answer, expected] : cases) {
        Server server{as_text(answer), as_text(answer)};
        http::Client client({.compression = true});
        for (int i = 0; i < 2; i++) {  // the connection stays good
            String file;
            io::StringWriter writer(file);
            auto response = client.get(server.address("/"), writer);
            test::check(bool(response));
            test::check(file == expected && response->size == expected.size());
            const auto coding = response->header("Content-Encoding");
            if (coding && *coding != "identity")
                test::check(!response->expected_size);
        }
        test::check(text::ends_with(server.finish()[0], "\nAccept: */*\nAccept-Encoding: gzip\n"));
        test::equal(server.connections, 1);
    }
}};

static test::Case raw{"compression that nobody has asked for", [] {
    const Vec<u8> answer = answer_with("Content-Encoding: gzip\r\n", core::bytes_of("raw"));
    for (bool is_on : {false, true}) {
        for (Str name : std::initializer_list<Str>{"Range", "accept-encoding"}) {
            Server server{as_text(answer)};
            http::Client client({.compression = is_on});
            String file;
            io::StringWriter writer(file);
            const http::Request::Header list[] = {{name, "x"}};
            auto response = client.get({.url = server.address("/"), .headers = {list, is_on ? 1u : 0u}}, writer);
            test::equal(file, "raw");
            test::check(response->expected_size == 3u);
            test::check(!text::contains(server.finish()[0], "gzip"));
        }
    }
}};

static test::Case damaged{"damaged and too large compressed answers", [] {
    const Vec<u8> packed = gzip(repeat("x", 100)), large = gzip(repeat("x", 101)), huge = gzip(repeat("x", 5'000'000));
    Vec<u8> wrong = packed.clone(), rest = packed.clone();
    wrong[packed.size() - 5] ^= 1;  // the checksum
    rest.push('x');
    // Parts that are stored and have nothing in them, without an end.
    Vec<u8> nothing;
    for (u8 byte : packed.slice(0, 10))
        nothing.push(byte);
    for (int i = 0; i < 1000; i++)
        for (u8 byte : {0, 0, 0, 0xff, 0xff})
            nothing.push(byte);
    Str gzip_header = "Content-Encoding: gzip\r\n";
    struct {
        Vec<u8> answer;
        Option<ErrorKind> kind;
    } cases[] = {
        {answer_with(gzip_header, packed), core::none},
        {answer_with(gzip_header, large), ErrorKind::too_large},
        {answer_with(gzip_header, huge, true), ErrorKind::too_large},
        {answer_with(gzip_header, nothing), ErrorKind::too_large},
        {answer_with(gzip_header, nothing, true), ErrorKind::too_large},
        {answer_with(gzip_header, wrong), ErrorKind::protocol},
        {answer_with(gzip_header, rest), ErrorKind::connection_lost},
        {answer_with(gzip_header, packed.slice(0, packed.size() - 1)), ErrorKind::connection_lost},
        {answer_with(gzip_header, core::bytes_of("plain text")), ErrorKind::protocol},
        {answer_with("Content-Encoding: br\r\n", packed), ErrorKind::protocol},
        {answer_with("Content-Encoding: gzip, gzip\r\n", packed), ErrorKind::protocol},
        {answer_with("Content-Encoding: gzip\r\nContent-Encoding: gzip\r\n", packed), ErrorKind::protocol},
    };
    for (auto& [answer, kind] : cases) {
        Server server{as_text(answer)};
        http::Options with = options();
        with.compression = true;
        String file;
        io::StringWriter writer(file);
        auto response = http::Client(with).get(server.address("/"), writer);
        test::check(response ? !kind : kind == response.error().kind);
        test::check(file.size() <= 100);
        server.finish();
    }
}};

static test::Case incomplete{"a text that ends within a character", [] {
    Server server{"HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\na\xc3"};
    http::Client client;
    String file;
    io::StringWriter writer(file);
    test::check(client.get(server.address("/"), writer).error().kind == ErrorKind::output);
}};
