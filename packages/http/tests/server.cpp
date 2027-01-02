// The server, mostly without a network. tests/interop.py has other clients.
import core;
import fmt;
import http;
import io;
import net;
import sync;
import test;
import text;
import thread;
import time;

using core::Option, core::Str, core::u8, core::usize;
using http::ServerOptions, http::ServerRequest, http::ServerResponse;
using text::String;

// Describes the request.
static void describe(ServerRequest& request, ServerResponse& response) {
    auto body = request.body.read_text();
    (void)response.send_text(fmt::format("{} {} [{}]", request.method, request.path,
                                         body ? body->as_str() : body.error().message()));
}

// What a client gets, without the date.
static String talk(Str input, http::Handler handler, const ServerOptions& options = {}) {
    io::MemoryReader reader(core::bytes_of(input));
    String output, result;
    io::StringWriter writer(output);
    http::serve(reader, writer, handler, options);
    for (Str part : text::split(output, "\r\n")) {
        if (text::starts_with(part, "Date: ")) {
            test::equal(part.size(), 35u);
            test::check(text::ends_with(part, " GMT"));
            continue;
        }
        if (!result.is_empty())
            result.push('|');
        result.append(part);
    }
    return result;
}

static String describe_all(Str input, const ServerOptions& options = {}) {
    return talk(input, describe, options);
}

static String ok(Str text, Str more = "") {
    return fmt::format("HTTP/1.1 200 OK|Content-Length: {}|{}Content-Type: text/plain; charset=utf-8||{}",
                       text.size(), more, text);
}

static test::Case requests{"server: requests", [] {
    test::equal(describe_all("GET / HTTP/1.1\r\nHost: a\r\n\r\n"), ok("GET / []"));
    test::equal(describe_all("GET /a%20b/%C3%A4?c=d HTTP/1.1\r\nHost:a\r\n\r\n"), ok("GET /a b/ä []"));
    test::equal(describe_all("PUT /x HTTP/1.1\r\nHost: a\r\nContent-Length: 3\r\n\r\nabc"),
                ok("PUT /x [abc]"));
    test::equal(describe_all("POST /x HTTP/1.1\r\nhost: a\r\ntransfer-encoding: Chunked\r\n\r\n"
                             "5;n=v\r\nhello\r\n00A\r\n, world...\r\n0\r\nA: b\r\n\r\n"),
                ok("POST /x [hello, world...]"));
    // several in a row, and an empty line between them
    test::equal(describe_all("POST /1 HTTP/1.1\r\nHost: a\r\nContent-Length: 1\r\n\r\nx\r\n"
                             "GET /2 HTTP/1.1\r\nHost: a\r\nConnection: close\r\n\r\n"
                             "GET /3 HTTP/1.1\r\nHost: a\r\n\r\n"),
                text::concat(ok("POST /1 [x]"), ok("GET /2 []", "Connection: close|")));
    test::equal(describe_all("GET / HTTP/1.0\r\n\r\nGET / HTTP/1.0\r\n\r\n"),
                ok("GET / []", "Connection: close|"));
    test::equal(describe_all("GET / HTTP/1.0\r\nConnection: Keep-Alive\r\n\r\n"),
                ok("GET / []", "Connection: keep-alive|"));
    test::equal(describe_all("GET http://b/c?d HTTP/1.1\r\nHost: a\r\n\r\n"), ok("GET /c []"));
    test::equal(describe_all("GET http://b?d HTTP/1.1\r\nHost: a\r\n\r\n"), ok("GET / []"));
    test::equal(describe_all("OPTIONS * HTTP/1.1\r\nHost: a\r\n\r\n"), ok("OPTIONS * []"));
    test::equal(describe_all(""), "");
    test::equal(describe_all("\r\n"), "");
}};

static test::Case details{"server: what a request says", [] {
    (void)talk("GET http://Name:80/s?q=a+b%26c&q=2&empty&bad=%zz HTTP/1.1\r\nHost: a\r\nX-Y:  1 \r\n"
               "x-y: 2\r\n\r\n",
               [](ServerRequest& r, ServerResponse&) {
                   test::equal(r.host, "Name:80");
                   test::equal(r.target, "http://Name:80/s?q=a+b%26c&q=2&empty&bad=%zz");
                   test::equal(*r.parameter("q"), "a b&c");
                   test::equal(*r.parameter("empty"), "");
                   test::check(!r.parameter("bad") && !r.parameter("other"));
                   test::equal(*r.header("X-y"), "1");
                   test::check(!r.header("X-Z"));
                   test::equal(r.headers.size(), 3u);
                   test::equal(r.body_size, 0u);
               });
}};

static test::Case dates{"date_text", [] {
    test::equal(http::date_text(time::Timestamp::from_unix_seconds(784111777)),
                "Sun, 06 Nov 1994 08:49:37 GMT");
    test::equal(http::status_text(404), "Not Found");
    test::equal(http::status_text(299), "");
}};

static test::Case wrong{"server: wrong requests", [] {
    struct {
        Str request;
        int status;
    } cases[] = {
        {"GET / HTTP/1.1\r\n\r\n", 400},  // no Host
        {"GET / HTTP/1.1\r\nHost: a\r\nHost: a\r\n\r\n", 400},
        {"GET / HTTP/1.1\r\nHost: a b\r\n\r\n", 400},
        {"GET / HTTP/1.1\nHost: a\n\n", 400},
        {"GET / HTTP/1.1\r\nHost: a\nX: b\r\n\r\n", 400},
        {"GET / HTTP/1.1\r\nHost: a\r\nX: b\rc\r\n\r\n", 400},
        {"GET  / HTTP/1.1\r\nHost: a\r\n\r\n", 400},
        {"GET / HTTP/1.1 \r\nHost: a\r\n\r\n", 400},
        {"GET /\r\nHost: a\r\n\r\n", 400},
        {"G@T / HTTP/1.1\r\nHost: a\r\n\r\n", 400},
        {"GET x HTTP/1.1\r\nHost: a\r\n\r\n", 400},
        {"GET * HTTP/1.1\r\nHost: a\r\n\r\n", 400},
        {"GET ftp://a/ HTTP/1.1\r\nHost: a\r\n\r\n", 400},
        {"GET http:///a HTTP/1.1\r\nHost: a\r\n\r\n", 400},
        {"GET /ä HTTP/1.1\r\nHost: a\r\n\r\n", 400},
        {"GET /a#b HTTP/1.1\r\nHost: a\r\n\r\n", 400},
        {"GET /%0a HTTP/1.1\r\nHost: a\r\n\r\n", 400},
        {"GET /%00 HTTP/1.1\r\nHost: a\r\n\r\n", 400},
        {"GET /%zz HTTP/1.1\r\nHost: a\r\n\r\n", 400},
        {"GET /%ff HTTP/1.1\r\nHost: a\r\n\r\n", 400},
        {"GET /../a HTTP/1.1\r\nHost: a\r\n\r\n", 400},
        {"GET /a/.. HTTP/1.1\r\nHost: a\r\n\r\n", 400},
        {"GET /a/%2e%2E/b HTTP/1.1\r\nHost: a\r\n\r\n", 400},
        {"GET /a%2f..%2fb HTTP/1.1\r\nHost: a\r\n\r\n", 400},
        {"GET / HTTP/2.0\r\nHost: a\r\n\r\n", 505},
        {"GET / http/1.1\r\nHost: a\r\n\r\n", 400},
        {"GET / HTTP/1.1\r\nHost: a\r\nno header\r\n\r\n", 400},
        {"GET / HTTP/1.1\r\nHost: a\r\nX : b\r\n\r\n", 400},
        {"GET / HTTP/1.1\r\nHost: a\r\n X: b\r\n\r\n", 400},
        {"GET / HTTP/1.1\r\nHost: a\r\nX: b\r\n c\r\n\r\n", 400},
        {"CONNECT a:1 HTTP/1.1\r\nHost: a\r\n\r\n", 501},
        {"GET / HTTP/1.1\r\nHost: a\r\nExpect: more\r\n\r\n", 417},
        {"GET / HTTP/1.1\r\nHost: a\r\nX: 1", 400},  // the client has gone
        // Everything that could hide a second request
        {"POST / HTTP/1.1\r\nHost: a\r\nContent-Length: +1\r\n\r\nx", 400},
        {"POST / HTTP/1.1\r\nHost: a\r\nContent-Length: 1,1\r\n\r\nx", 400},
        {"POST / HTTP/1.1\r\nHost: a\r\nContent-Length: 1\r\nContent-Length: 1\r\n\r\nx", 400},
        {"POST / HTTP/1.1\r\nHost: a\r\nContent-Length: 18446744073709551616\r\n\r\nx", 400},
        {"POST / HTTP/1.1\r\nHost: a\r\nContent-Length: 1\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n", 400},
        {"POST / HTTP/1.1\r\nHost: a\r\nTransfer-Encoding: chunked\r\nTransfer-Encoding: chunked\r\n\r\n", 400},
        {"POST / HTTP/1.1\r\nHost: a\r\nTransfer-Encoding: gzip, chunked\r\n\r\n", 501},
        {"POST / HTTP/1.0\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n", 400},
    };
    for (auto& [request, status] : cases) {
        bool is_called = false;
        String both = text::concat(request, "GET /hidden HTTP/1.1\r\nHost: a\r\n\r\n");
        String result = talk(status == 400 && text::ends_with(request, "X: 1") ? request : both.as_str(),
                             [&](ServerRequest&, ServerResponse&) { is_called = true; });
        if (is_called || !text::starts_with(result, fmt::format("HTTP/1.1 {} ", status)) ||
            !text::contains(result, "|Connection: close|"))
            test::fail(fmt::format("{}: {}", request, result));
    }
}};

static test::Case wrong_bodies{"server: wrong bodies", [] {
    constexpr Str head = "POST / HTTP/1.1\r\nHost: a\r\nTransfer-Encoding: chunked\r\n\r\n";
    for (Str body : {Str("x\r\n"), Str("\r\n"), Str("-1\r\n"), Str("1\nx\r\n"), Str("1\r\nxy\r\n"),
                     Str("1\r\nx\n0\r\n\r\n"), Str("10000000000000000\r\n"), Str("1;a\nb\r\nx\r\n"),
                     Str("0\r\nA: b\n\r\n"), Str("5\r\nhel"), Str("")}) {
        // A handler that answers nothing
        String result = talk(text::concat(head, body), [](ServerRequest& request, ServerResponse&) {
            test::check(!request.body_size);
            test::check(!request.body.read_text());
            test::check(!request.body.read_text());
        });
        test::check(text::starts_with(result, "HTTP/1.1 400 Bad Request|"));
        // One that does not care
        result = talk(text::concat(head, body, "GET /hidden HTTP/1.1\r\nHost: a\r\n\r\n"),
                      [](ServerRequest& request, ServerResponse& response) {
                          test::equal(request.path, "/");
                          (void)response.send_text("x");
                      });
        test::check(text::starts_with(result, "HTTP/1.1 200 OK|"));
    }
    String result = describe_all("POST / HTTP/1.1\r\nHost: a\r\nContent-Length: 5\r\n\r\nhel");
    test::equal(result, ok("POST / [unexpected end of the data]", "Connection: close|"));
}};

static test::Case limits{"server: limits", [] {
    ServerOptions options{.body_limit = 5, .head_limit = 100};
    auto sized = [](Str body) {
        return fmt::format("POST / HTTP/1.1\r\nHost: a\r\nContent-Length: {}\r\n\r\n{}", body.size(), body);
    };
    test::equal(describe_all(sized("12345"), options), ok("POST / [12345]"));
    test::check(text::starts_with(describe_all(sized("123456"), options),
                                  "HTTP/1.1 413 Content Too Large|"));
    constexpr Str chunked = "POST / HTTP/1.1\r\nHost: a\r\nTransfer-Encoding: chunked\r\n\r\n";
    test::equal(describe_all(text::concat(chunked, "3\r\n123\r\n2\r\n45\r\n0\r\n\r\n"), options),
                ok("POST / [12345]"));
    auto only_read = [](ServerRequest& request, ServerResponse&) {
        auto text = request.body.read_text();
        test::check(!text && text.error().is_too_long());
    };
    for (Str body : {Str("3\r\n123\r\n3\r\n456\r\n0\r\n\r\n"), Str("6\r\n123456\r\n0\r\n\r\n")})
        test::check(text::starts_with(talk(text::concat(chunked, body), only_read, options),
                                      "HTTP/1.1 413 "));

    String head = text::concat("GET / HTTP/1.1\r\nHost: a\r\nX: ", text::repeat("x", 69), "\r\n\r\n");
    test::equal(head.size(), 101u);
    test::check(text::starts_with(describe_all(head, options), "HTTP/1.1 431 "));
    test::check(text::starts_with(describe_all(text::repeat("x", 1000), options), "HTTP/1.1 431 "));
    test::check(text::starts_with(describe_all(head), "HTTP/1.1 200 "));
    // Headers of pieces without an end
    String pieces(chunked);
    pieces.append(text::concat("1;", text::repeat("x", 9000), "\r\nx\r\n0\r\n\r\n"));
    test::check(text::contains(describe_all(pieces), "[the data are not valid]"));
}};

static test::Case permission{"server: 100-continue", [] {
    constexpr Str request = "POST / HTTP/1.1\r\nHost: a\r\nContent-Length: 2\r\n"
                            "Expect: 100-Continue\r\n\r\nhi";
    test::equal(describe_all(request), text::concat("HTTP/1.1 100 Continue||", ok("POST / [hi]")));
    // The permission comes before an answer that starts early.
    test::equal(talk(request, [](ServerRequest& q, ServerResponse& r) {
                    io::Writer& out = r.start("a/b", q.body_size);
                    (void)out.write_text(*q.body.read_text());
                }),
                "HTTP/1.1 100 Continue||HTTP/1.1 200 OK|Content-Length: 2|Content-Type: a/b||hi");
    test::equal(talk(request, [](ServerRequest& q, ServerResponse& r) {
                    io::Writer& out = (r.status = 400, r.start("a/b", 2));
                    (void)out.write_text(*q.body.read_text());
                }),
                "HTTP/1.1 400 Bad Request|Content-Length: 2|Connection: close|Content-Type: a/b||hi");
    // Without reading, nobody knows whether the client still sends the body.
    String result = talk(request, [](ServerRequest&, ServerResponse& r) { (void)r.send_error(403); });
    test::equal(result, "HTTP/1.1 403 Forbidden|Content-Length: 14|Connection: close|"
                        "Content-Type: text/plain; charset=utf-8||403 Forbidden\n");
}};

static constexpr Str get = "GET / HTTP/1.1\r\nHost: a\r\n\r\n", head = "HEAD / HTTP/1.1\r\nHost: a\r\n\r\n",
                     old = "GET / HTTP/1.0\r\n\r\n";

static test::Case responses{"server: responses", [] {
    test::equal(talk(get, [](ServerRequest&, ServerResponse&) {}),
                "HTTP/1.1 200 OK|Content-Length: 0||");
    test::equal(talk(get, [](ServerRequest&, ServerResponse& r) { r.status = 204; }),
                "HTTP/1.1 204 No Content||");
    test::equal(talk(get, [](ServerRequest&, ServerResponse& r) {
                    r.status = 599;
                    r.set_header("X-A", "1");
                    r.add_header("Set-Cookie", "a");
                    r.add_header("Set-Cookie", "b");
                    r.set_header("x-a", "2\r\nEvil: 1\tä");
                    (void)r.send("a/b", core::bytes_of("x"));
                }),
                "HTTP/1.1 599 |Content-Length: 1|Set-Cookie: a|Set-Cookie: b|x-a: 2  Evil: 1 ä|"
                "Content-Type: a/b||x");
    test::equal(talk(get, [](ServerRequest&, ServerResponse& r) { (void)r.redirect("/b"); }),
                "HTTP/1.1 303 See Other|Content-Length: 3|Location: /b|"
                "Content-Type: text/plain; charset=utf-8||/b\n");
    test::equal(talk(head, describe), "HTTP/1.1 200 OK|Content-Length: 9|"
                                      "Content-Type: text/plain; charset=utf-8||");
}};

static test::Case streams{"server: answers in pieces", [] {
    auto pieces = [](ServerRequest&, ServerResponse& r) {
        io::Writer& out = r.start("a/b");
        test::check(r.is_started());
        (void)out.write_text("one");
        (void)out.write_text("two");
        (void)out.flush();
        (void)out.write_text("three");
    };
    test::equal(talk(get, pieces), "HTTP/1.1 200 OK|Transfer-Encoding: chunked|Content-Type: a/b||"
                                   "6|onetwo|5|three|0||");
    test::equal(talk(head, pieces), "HTTP/1.1 200 OK|Transfer-Encoding: chunked|Content-Type: a/b||");
    test::equal(talk(old, pieces), "HTTP/1.1 200 OK|Connection: close|Content-Type: a/b||onetwothree");

    auto sized = [](ServerRequest&, ServerResponse& r) {
        io::Writer& out = r.start("a/b", 3);
        test::check(bool(out.write_text("ab")));
        test::check(out.write_text("cd").error().is_too_long());
    };
    // Too little: there is no second answer.
    test::equal(talk(text::concat(get, get), sized),
                "HTTP/1.1 200 OK|Content-Length: 3|Content-Type: a/b||ab");
    String large = text::repeat("0123456789", 5000);
    String result = talk(get, [&](ServerRequest&, ServerResponse& r) {
        io::Writer& out = r.start("a/b");
        (void)out.write_text("x");
        (void)out.write_text(large);
    });
    test::check(text::ends_with(result, text::concat("||1|x|c350|", large, "|0||")));
    test::equal(talk(text::concat(get, get), [](ServerRequest&, ServerResponse& r) {
                    (void)r.start("a/b").write_text("x");
                    r.cancel();
                }),
                "HTTP/1.1 200 OK|Transfer-Encoding: chunked|Content-Type: a/b||");
}};

static test::Case mistakes{"server: mistakes of a handler", [] {
    auto panics = [](http::Handler handler, Str message) {
        (void)talk(get, [&](ServerRequest& request, ServerResponse& response) {
            test::panics([&] { handler(request, response); }, message);
            response.status = 200;
        });
    };
    panics([](ServerRequest&, ServerResponse& r) { r.set_header("a b", ""); },
           "the name of the header is not valid");
    panics([](ServerRequest&, ServerResponse& r) { r.add_header("content-length", "1"); },
           "the server sends this header itself");
    panics([](ServerRequest&, ServerResponse& r) { (void)r.send_error(100); },
           "the status is not from 200 to 599");
    panics([](ServerRequest&, ServerResponse& r) { (void)r.redirect("/", 200); },
           "the status of a redirection is not from 300 to 399");
    auto twice = [&](http::Handler again, Str message) {
        (void)talk(get, [&](ServerRequest& request, ServerResponse& response) {
            (void)response.send_text("x");
            test::panics([&] { again(request, response); }, message);
        });
    };
    twice([](ServerRequest&, ServerResponse& r) { (void)r.send_text("y"); },
          "the response was sent before");
    twice([](ServerRequest&, ServerResponse& r) { r.set_header("a", ""); },
          "a header is set after sending the response");
    test::panics([] {
        http::Server none(*net::TcpListener::bind({net::IpAddress::local_v4(), 0}),
                          {.connection_limit = 0});
    }, "a limit of the server is 0");
}};

// With connections

namespace {

// Runs until the end of the block. Keeps the handler.
template <class F>
class Running {
public:
    explicit Running(F handler, const ServerOptions& options = {})
        : handler_(core::move(handler)), server(*net::TcpListener::bind({net::IpAddress::local_v4(), 0}), options),
          thread_(thread::spawn([this] { server.run(handler_); })) {}
    ~Running() { server.shut_down(); }

    net::TcpStream connect() {
        auto stream = *net::TcpStream::connect(*server.address());
        stream.set_timeout(time::seconds(10));
        return stream;
    }
    String address(Str path) { return fmt::format("http://{}{}", *server.address(), path); }

private:
    F handler_;

public:
    http::Server server;

private:
    thread::Thread<void> thread_;
};

}  // namespace

// Everything up to the end of the connection.
static String rest_of(net::TcpStream& stream) {
    return stream.read_text().value_or(String("(broken)"));
}

static test::Case network{"Server: many clients", [] {
    Running running([](ServerRequest& request, ServerResponse& response) {
        test::check(request.remote.ip == net::IpAddress::local_v4());
        describe(request, response);
    });
    thread::parallel(6, [&](usize k) {
        http::Client client;
        for (int i = 0; i < 100; i++) {
            String file, body = text::repeat("x", k * 5000);
            io::StringWriter writer(file);
            auto response = client.send({.url = running.address(fmt::format("/{}", i)),
                                         .method = "POST", .body = core::bytes_of(body)}, writer);
            test::equal(response->status, 200);
            test::equal(file, fmt::format("POST /{} [{}]", i, body));
        }
    });
}};

static test::Case too_many{"Server: too many clients", [] {
    Running running(describe, {.connection_limit = 2});
    auto a = running.connect(), b = running.connect();
    for (net::TcpStream* stream : {&a, &b}) {
        (void)stream->write_text(get);
        u8 byte[1];
        test::check(bool(stream->read_exact(byte)));
    }
    test::equal(running.server.connection_count(), 2u);
    auto c = running.connect();
    (void)c.write_text(get);
    test::check(text::starts_with(rest_of(c), "HTTP/1.1 503 Service Unavailable\r\n"));
    a.shut_down();
    // Soon there is a place again.
    for (auto start = time::Instant::now();;) {
        auto d = running.connect();
        (void)d.write_text("GET / HTTP/1.0\r\n\r\n");
        if (text::starts_with(rest_of(d), "HTTP/1.1 200 "))
            break;
        test::check(start.elapsed() < time::seconds(10));
    }
}};

static test::Case slow{"Server: slow clients", [] {
    const auto limit = time::milliseconds(400);
    Running running([](ServerRequest& request, ServerResponse& response) {
        if (request.path == "/large") {
            String piece = text::repeat("x", 100'000);
            io::Writer& out = response.start("a/b");
            for (int i = 0; i < 1000; i++)
                if (!out.write_text(piece))
                    return;
            test::fail("the client has read nothing, and nobody noticed it");
        }
        if (request.path == "/wait")  // this is not the fault of the client
            time::sleep(time::milliseconds(700));
        auto text = request.body.read_text();
        if (text)
            (void)response.send_text("good");
    }, {.idle_timeout = limit, .head_timeout = limit, .progress_timeout = limit});
    auto silent = running.connect(), slow_head = running.connect(), slow_body = running.connect(),
         reads_nothing = running.connect(), good = running.connect();
    (void)slow_head.write_text("GET /");
    (void)slow_body.write_text("POST / HTTP/1.1\r\nHost: a\r\nContent-Length: 5\r\n\r\nabc");
    (void)reads_nothing.write_text("GET /large HTTP/1.1\r\nHost: a\r\n\r\n");
    (void)good.write_text("GET /wait HTTP/1.1\r\nHost: a\r\n\r\n");
    test::equal(rest_of(silent), "");
    test::check(text::starts_with(rest_of(slow_head), "HTTP/1.1 408 Request Timeout\r\n"));
    test::check(text::starts_with(rest_of(slow_body), "HTTP/1.1 408 Request Timeout\r\n"));
    test::check(text::ends_with(rest_of(good), "\r\n\r\ngood"));
    while (running.server.connection_count() > 0)
        time::sleep(time::milliseconds(1));
}};

static test::Case refused{"Server: the answer arrives although the body was not read", [] {
    Running running([](ServerRequest&, ServerResponse& r) { (void)r.send_error(403); },
                    {.body_limit = 50'000'000});
    for (Str size : {Str("20000000"), Str("60000000")}) {
        auto stream = running.connect();
        (void)stream.print("POST / HTTP/1.1\r\nHost: a\r\nContent-Length: {}\r\n\r\n", size);
        (void)stream.write_text(text::repeat("x", 100'000));
        String answer = rest_of(stream);
        test::check(text::starts_with(answer, size == "20000000" ? Str("HTTP/1.1 403 ")
                                                                 : Str("HTTP/1.1 413 ")));
    }
}};

static test::Case ending{"Server: shut_down", [] {
    sync::Atomic<bool> has_begun;
    http::Server server(*net::TcpListener::bind({net::IpAddress::local_v4(), 0}));
    auto handler = [&](ServerRequest&, ServerResponse& response) {
        has_begun.store(true);
        time::sleep(time::milliseconds(50));
        (void)response.send_text("finished");
    };
    auto thread = thread::spawn([&] { server.run(handler); });
    auto idle = *net::TcpStream::connect(*server.address());
    auto busy = *net::TcpStream::connect(*server.address());
    (void)busy.write_text(get);
    while (!has_begun.load())
        thread::yield();
    auto start = time::Instant::now();
    server.shut_down();
    String answer = rest_of(busy);
    test::check(text::ends_with(answer, "finished"));
    test::check(text::contains(answer, "Connection: close\r\n"));
    test::equal(rest_of(idle), "");
    thread.join();
    test::check(start.elapsed() < time::seconds(5));

    // A client that never finishes, and a handler that can stop the server
    http::Server other(*net::TcpListener::bind({net::IpAddress::local_v4(), 0}),
                       {.shut_down_timeout = time::milliseconds(50)});
    auto second = thread::spawn([&] {
        other.run([&](ServerRequest& request, ServerResponse&) {
            other.shut_down();
            (void)request.body.read_text();
        });
    });
    auto stuck = *net::TcpStream::connect(*other.address());
    (void)stuck.write_text("POST / HTTP/1.1\r\nHost: a\r\nContent-Length: 5\r\n\r\nabc");
    start = time::Instant::now();
    second.join();
    test::check(start.elapsed() < time::seconds(5));
}};
