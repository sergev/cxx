// Getting files.
export module http:client;

import core;
import alloc;
import io;
import text;
import time;
import x509;
import :error;
import :url;

class Connection;

export namespace http {

struct Options {
    // Who may say that a server is the right one. Several clients can share them. Without this, the
    // client loads those of the system when it needs them.
    const x509::Roots* roots = nullptr;
    // The largest file that is accepted.
    u64 limit = core::max_of<u64>;
    i32 redirections = 5;
    // For reaching a server, with everything that is needed before the request can be sent. Finding the
    // address by the name is not included.
    time::Duration connect_timeout = time::seconds(10);
    // Gives up if fewer bytes arrive in this time.
    time::Duration patience = time::seconds(30);
    u64 least_bytes = 30 * 1024;
    Str user_agent = "cxx-http/0.1";
};

struct Response {
    u16 status;    // 200 if everything is good, 404 if there is no such file
    String address;  // where it was found, after all redirections
    u64 size;      // of what was written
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
    Result<Response> get(Str address, io::Writer& output);

private:
    struct Head;
    Result<Response> get_one(const Url& url, io::Writer& output, String& location);
    Result<Head> ask(const Url& url);
    Result<u64> read_body(const Head& head, io::Writer& output, u64 limit);

    Options options_;
    Option<x509::Roots> own_roots_;
    Option<alloc::Box<Connection>> connection_;
    String connected_to_;
};

}  // namespace http
