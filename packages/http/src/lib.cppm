// Package `http`: getting files from web servers, with HTTP/1.1 (RFC 9112) and with or without TLS.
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
//     http::Request request{.address = address, .headers = headers};
//     client.get(request, writer, [](const http::Response& r) { return r.status == 200; });
//
// Follows redirections, but never from https:// to http://. Uses a proxy if the usual environment
// variables name one; see `Client`. Other methods than GET, compression, cookies and HTTP/2 are not
// supported.
export module http;

export import :error;
export import :url;
import :proxy;
import :connection;
export import :client;
