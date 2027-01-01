// A client and a server in the same program, without TLS. tests/interop.py has the rest.
import core;
import collections;
import fmt;
import http;
import io;
import net;
import test;
import text;
import thread;
import time;

using collections::Vec;
using core::Str, core::u8, core::usize;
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

static http::Options options() {
    http::Options result;
    result.size_limit = 100;
    result.progress_timeout = time::milliseconds(200);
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
    http::Client client(options());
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
