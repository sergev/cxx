// Getting files, and sending requests.
export module http:client;

import core;
import alloc;
import collections;
import io;
import sync;
import text;
import time;
import x509;
import :error;
import :url;

class Connection;

export namespace http {

using collections::Vec;
using core::Location;

struct Options {
    // Who may say that a server is the right one. Several clients can share them. Without this, the
    // client loads those of the system when it needs them.
    const x509::Roots* roots = nullptr;
    // The largest file that is accepted.
    u64 size_limit = core::max_of<u64>;
    i32 redirection_limit = 5;
    // For reaching a server, with everything that is needed before the request can be sent. Finding
    // the address by the name is not included.
    time::Duration connect_timeout = time::seconds(10);
    // Gives up if fewer bytes arrive in this time.
    time::Duration progress_timeout = time::seconds(30);
    u64 progress_bytes = 30 * 1024;
    Str user_agent = "cxx-http/0.1";
    // Asks servers to compress files with gzip, and decompresses them. Not for requests that have
    // "Accept-Encoding" or "Range" themselves. The size of a compressed file is not known before,
    // and `size_limit` is for the decompressed one. Set it: a small answer can become a very large
    // file.
    bool compression = false;
    // As soon as another thread sets this to true, requests fail with `canceled`, within a tenth
    // of a second. Only finding and reaching a server can take longer. It must exist as long as
    // the client.
    const sync::Atomic<bool>* stop = nullptr;
};

struct Request {
    struct Header {
        Str name, value;
    };
    Str url;
    // For example {"Range", "bytes=1000-"}. They replace the usual "User-Agent" and "Accept". Those
    // that belong to the connection, such as "Host", are an error. "Authorization" and "Cookie" are
    // not sent to another server if this one redirects to it.
    Span<const Header> headers{};
    // Such as "POST", "PUT", "DELETE" or "HEAD", in capital letters. Everything except "CONNECT" is
    // possible.
    Str method = "GET";
    // What is sent to the server. The header "Content-Type" should say what it is.
    Span<const u8> body{};
};

struct Response {
    struct Header {
        String name, value;
    };
    u16 status;      // 200 if everything is good, 404 if there is no such file
    String url;      // where it was found, after all redirections
    u64 size = 0;    // of what was written
    Option<u64> expected_size{};  // of the file, if the server says it before
    Vec<Header> headers{};        // as they were sent, also if the file was decompressed

    // The value of the first header with this name. Small and large letters are the same.
    Option<Str> header(Str name) const;
};

// Keeps its connection for the next file from the same server. Different threads need different
// clients.
//
// The environment can name a proxy, in the same way as for curl:
//
//   - https_proxy or HTTPS_PROXY for https://, and http_proxy for http://. Otherwise all_proxy or
//     ALL_PROXY.
//   - The value is such as "http://user:password@proxy.example:3128". The proxy must speak HTTP.
//   - no_proxy or NO_PROXY is a list of hosts that need none, separated by commas. Each stands also
//     for everything below it, and `*` for all.
class Client {
public:
    explicit Client(const Options& options = {});
    Client(Client&& other);
    Client& operator=(Client&& other);
    ~Client();

    // Writes the file to `output`, and flushes it. Any status is a success here; then the output
    // gets what the server says about it. After an error the output can have a part of the file.
    Result<Response> get(Str url, io::Writer& output) { return send({.url = url}, output); }
    // The same as `send`. Panics if the request has another method, or a body.
    Result<Response> get(const Request& request, io::Writer& output,
                         Location at = Location::here());
    Result<Response> get(const Request& request, io::Writer& output,
                         core::FunctionRef<bool(const Response&)> accept,
                         Location at = Location::here());

    // Sends a request with any method, and writes the answer to `output` in the same way.
    //
    // A redirection with status 303, and for "POST" also 301 and 302, is followed with "GET" and
    // without the body. With the others, the next server gets the same method and body.
    //
    // If the connection is lost, the server may have done what it was asked for. Only requests
    // that can be repeated without harm are sent again, and only if the connection was an old one.
    Result<Response> send(const Request& request, io::Writer& output);
    // First shows the response, whose `size` is still 0. If the function returns false, nothing is
    // written, and the result is the response as it was. Redirections are not shown.
    Result<Response> send(const Request& request, io::Writer& output,
                          core::FunctionRef<bool(const Response&)> accept);

private:
    struct Head;
    struct Message;
    Result<Message> make_message(const Request& request, bool has_secrets, bool has_body) const;
    Result<Response> send_one(const Url& url, const Message& message, io::Writer& output,
                              core::FunctionRef<bool(const Response&)> accept, String& location);
    Result<Head> ask(const Url& url, const Message& message);
    Result<u64> read_body(const Head& head, io::Writer& output, u64 limit);

    Options options_;
    Option<x509::Roots> own_roots_;
    Option<alloc::Box<Connection>> connection_;
    String connected_to_;
};

}  // namespace http
