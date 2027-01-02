// Package `http`: getting files from web servers, sending requests to them, and answering requests,
// with HTTP/1.1 (RFC 9112). The client can use TLS.
//
//     http::Client client;
//     text::String page;
//     io::StringWriter writer(page);
//     auto response = client.get("https://example.com/", writer);
//     if (!response)
//         io::eprintln("{}", response.error());
//     else if (response->status != 200)
//         io::eprintln("the server answered with status {}", response->status);
//
// A `Request` can have headers, and a function can look at the response before the file is written:
//
//     http::Request request{.url = address, .headers = headers};
//     client.get(request, writer, [](const http::Response& r) { return r.status == 200; });
//
// `send` is for all other methods:
//
//     client.send({.url = address, .method = "PUT", .body = core::bytes_of(text)}, writer);
//
// A `Server` calls a function for each request:
//
//     http::Server server(*net::TcpListener::bind(address));
//     server.run([](http::ServerRequest& request, http::ServerResponse& response) {
//         (void)response.send_text("Hello");
//     });
//
// The client follows redirections, but never from https:// to http://. Uses a proxy if the usual environment
// variables name one; see `Client`. Cookies and HTTP/2 are not supported, and a request of
// the client is in memory as a whole.
export module http;

export import :error;
export import :url;
import :syntax;
import :proxy;
import :connection;
import :body;
export import :client;
import :incoming;
export import :server;
import :exchange;
