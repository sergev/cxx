// Answering requests.
export module http:server;

import core;
import alloc;
import collections;
import io;
import net;
import sync;
import text;
import time;
import tls;
import :client;
import :error;

namespace http {
class ServerConnection;
}  // namespace http

export namespace http {

// What a client asks for.
struct ServerRequest {
    using Header = Response::Header;

    // Such as "GET" or "POST". A request with "HEAD" wants only the headers of the answer: answer
    // it like "GET", and the server leaves out the rest.
    String method{};
    // Starts with `/`. %20 and so on are replaced by what they stand for, and what follows a `?` is
    // not here. There are no parts "." and "..", so that the path cannot lead out of a directory.
    String path{};
    String target{};         // the path as it was sent, with everything that follows
    String host{};           // the name by which the client knows the server, perhaps with a port
    Vec<Header> headers{};
    net::SocketAddress remote;      // the client, or a proxy in between
    Option<u64> body_size{};        // nothing if it is not known before. 0 if there is no body
    // What the client sends, for example with "POST". Reading fails with "too long" after
    // ServerOptions::body_limit, and with "timed out" if the client is too slow.
    io::Reader& body;
    bool is_secure = false;  // whether the connection is encrypted

    // The value of the first header with this name. Small and large letters are the same.
    Option<Str> header(Str name) const;
    // The value of "name" in an address such as "/search?name=value&other=1". %20 and so on are
    // replaced, and `+` by a space. Nothing if it is not there, or if it is not valid.
    Option<String> parameter(Str name) const;
};

// What the server answers. Each request needs one call of a function that sends something. Without
// one, the client gets the status and the headers.
//
// Sending fails if the client is gone or too slow. Most handlers can ignore that.
class ServerResponse {
public:
    // At first 200. Must be set before sending, and from 200 to 599.
    u16 status = 200;

    ServerResponse(const ServerResponse&) = delete;

    // Replaces headers with this name, or adds one. Control characters in the value become spaces,
    // so that it cannot contain another header. Panics if the name is not valid, if the header
    // belongs to the connection, such as "Content-Length", or after sending.
    void set_header(Str name, Str value, Location at = Location::here());
    // Keeps others with the same name, which only "Set-Cookie" needs.
    void add_header(Str name, Str value, Location at = Location::here());

    // All these panic if something was sent before.

    // Sends all at once. The type is such as "application/json" or "text/html; charset=utf-8".
    io::Result<void> send(Str type, Span<const u8> body, Location at = Location::here());
    io::Result<void> send(Str type, Str text, Location at = Location::here()) {
        return send(type, core::bytes_of(text), at);
    }
    io::Result<void> send_text(Str text, Location at = Location::here()) {
        return send("text/plain; charset=utf-8", text, at);
    }
    // Sends a status with a few words for people, such as "404 Not Found".
    io::Result<void> send_error(u16 status, Location at = Location::here());
    // Sends the client to another address. 303 means to get it with "GET"; 308 is for what has
    // moved for ever.
    io::Result<void> redirect(Str location, u16 status = 303, Location at = Location::here());

    // For what is too large for the memory, or is not ready yet. If the size is given, exactly so
    // much must be written; otherwise, the client sees that the connection breaks. Small pieces are
    // collected, until `flush` of the writer or the end.
    io::Writer& start(Str type, Option<u64> size = core::none, Location at = Location::here());

    // Breaks the connection, so that the client sees that something is missing. For a failure after
    // `start`. Does nothing if all was sent already.
    void cancel();

    // Whether something was sent.
    bool is_started() const;

private:
    friend class Exchange;
    class State;
    explicit ServerResponse(State& state) : state_(state) {}
    State& state_;
};

// The function that answers requests. It is called in several threads at the same time.
using Handler = core::FunctionRef<void(ServerRequest&, ServerResponse&)>;

struct ServerOptions {
    // Each connection has a thread. Clients above this get the status 503.
    usize connection_limit = 1000;
    // The largest body of a request. Otherwise the client gets the status 413.
    u64 body_limit = 1024 * 1024;
    // For the address and the headers of a request together.
    usize head_limit = 32 * 1024;
    // How long a connection may be silent between two requests.
    time::Duration idle_timeout = time::seconds(60);
    // For sending the headers of a request.
    time::Duration head_timeout = time::seconds(20);
    // Gives up if waiting for a client takes so long before so many bytes are sent or received. The
    // time in which the handler works does not count.
    time::Duration progress_timeout = time::seconds(30);
    u64 progress_bytes = 30 * 1024;
    // How long `run` waits for unfinished requests after `shut_down`.
    time::Duration shut_down_timeout = time::seconds(10);
};

// Answers requests with HTTP/1.1 and 1.0.
//
//     http::Server server(*net::TcpListener::bind({net::IpAddress::local_v4(), 8080}));
//     server.run([](http::ServerRequest& request, http::ServerResponse& response) {
//         (void)response.send_text(text::concat("You want ", request.path));
//     });
//
// This alone has no encryption. For https://, call `use_tls` before `run`:
//
//     auto identity = tls::Identity::load("fullchain.pem", "privkey.pem");
//     server.use_tls(*core::move(identity));
class Server {
public:
    // Panics if a limit in the options is 0.
    explicit Server(net::TcpListener listener, const ServerOptions& options = {},
                    Location at = Location::here());
    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;
    ~Server();

    // From now on, clients must use https://, with TLS 1.3. Each gets the first certificate that is
    // for the name that it wants, or else the first one. Can be called again while the server runs,
    // if there are new certificates; then only new connections use them. Panics if there are none.
    void use_tls(tls::Identity identity);
    void use_tls(Vec<tls::Identity> identities, Location at = Location::here());

    // Answers requests until `shut_down`. Then finishes those that have begun, and returns. A
    // handler that never returns keeps it waiting. Panics if the system does not allow even one
    // thread.
    void run(Handler handler);
    // Ends `run`. Any thread may call this, also a handler.
    void shut_down();

    io::Result<net::SocketAddress> address() const { return listener_.local_address(); }
    // How many clients are connected.
    usize connection_count() const;

private:
    friend class ServerConnection;
    struct Connections {
        ServerConnection* first = nullptr;
        usize count = 0;
    };
    struct Certificates {
        Vec<tls::Identity> identities;
        Vec<const tls::Identity*> pointers;
    };
    void finish_all();

    net::TcpListener listener_;
    ServerOptions options_;
    sync::Atomic<bool> is_stopping_;
    mutable sync::Mutex<Connections> connections_;
    sync::Condition changed_;
    sync::Mutex<Option<sync::Arc<Certificates>>> certificates_;
};

// Answers the requests that come from a reader, one after the other, until it ends or something is
// wrong. For tests, and for connections that are not TCP. Of the options, only the limits for sizes
// count. `remote` of the requests is 0.0.0.0.
void serve(io::Reader& input, io::Writer& output, Handler handler, const ServerOptions& options = {});

// The form of dates in headers such as "Last-Modified": "Thu, 31 Dec 2026 18:30:05 GMT".
String date_text(time::Timestamp moment);

// The usual words for a status, such as "Not Found" for 404. "" if there are none.
Str status_text(u16 status);

}  // namespace http
