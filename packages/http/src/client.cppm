// Getting files.
export module http:client;

import core;
import alloc;
import collections;
import io;
import text;
import time;
import x509;
import :error;
import :url;

class Connection;

export namespace http {

using collections::Vec;

struct Options {
    // Who may say that a server is the right one. Several clients can share them. Without this, the
    // client loads those of the system when it needs them.
    const x509::Roots* roots = nullptr;
    // The largest file that is accepted.
    u64 size_limit = core::max_of<u64>;
    i32 redirection_limit = 5;
    // For reaching a server, with everything that is needed before the request can be sent. Finding the
    // address by the name is not included.
    time::Duration connect_timeout = time::seconds(10);
    // Gives up if fewer bytes arrive in this time.
    time::Duration progress_timeout = time::seconds(30);
    u64 progress_bytes = 30 * 1024;
    Str user_agent = "cxx-http/0.1";
};

struct Request {
    struct Header {
        Str name, value;
    };
    Str url;
    // For example {"Range", "bytes=1000-"}. They replace the usual "User-Agent" and "Accept". Those that
    // belong to the connection, such as "Host", are an error. "Authorization" and "Cookie" are not sent
    // to another server if this one redirects to it.
    Span<const Header> headers{};
};

struct Response {
    struct Header {
        String name, value;
    };
    u16 status;      // 200 if everything is good, 404 if there is no such file
    String url;      // where it was found, after all redirections
    u64 size = 0;    // of what was written
    Option<u64> expected_size{};  // of the file, if the server says it before
    Vec<Header> headers{};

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

    // Writes the file to `output`. Any status is a success here; then the output gets what the server
    // says about it. After an error the output can have a part of the file.
    Result<Response> get(Str url, io::Writer& output) { return get(Request{url}, output); }
    Result<Response> get(const Request& request, io::Writer& output);
    // The same, but first shows the response, whose `size` is still 0. If the function returns false,
    // nothing is written, and the result is the response as it was. Redirections are not shown.
    Result<Response> get(const Request& request, io::Writer& output,
                         core::FunctionRef<bool(const Response&)> accept);

private:
    struct Head;
    Result<Response> get_one(const Url& url, Str headers, io::Writer& output,
                             core::FunctionRef<bool(const Response&)> accept, String& location);
    Result<Head> ask(const Url& url, Str headers);
    Result<u64> read_body(const Head& head, io::Writer& output, u64 limit);

    Options options_;
    Option<x509::Roots> own_roots_;
    Option<alloc::Box<Connection>> connection_;
    String connected_to_;
};

}  // namespace http
