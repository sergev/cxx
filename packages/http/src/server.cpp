module http;

import core;
import collections;
import io;
import net;
import sync;
import sys;
import text;
import thread;
import time;
import tls;

using time::Duration, time::Instant;

namespace http {

// One client. Measures the time, but only while it waits for the client.
class ServerConnection : public io::Reader, public io::Writer, public Watcher {
public:
    ServerConnection(Server& server, net::TcpStream stream);
    ServerConnection(const ServerConnection&) = delete;
    ~ServerConnection();

    void serve(Handler handler);
    // Says that there are too many.
    void refuse();

    io::Result<usize> read(Span<u8> buffer) override {
        return run([&] { return stream_.read(buffer); });
    }
    io::Result<usize> write(Span<const u8> data) override {
        if (is_lost_)
            return io::Error(sys::Error(io::ErrorKind::timed_out));
        auto result = run([&] { return stream_.write(data); });
        is_lost_ = !result;
        return result;
    }
    bool start_idle() override;
    void start_head() override;
    void start_transfer() override;
    bool is_ending() const override { return server_.is_stopping_.load(); }

private:
    friend class Server;
    template <class F> io::Result<usize> run(F&& function);
    void wait_for_end();

    Server& server_;
    net::TcpStream stream_;
    Option<Instant> deadline_;
    Duration waited_;  // since the last `progress_bytes`
    u64 count_ = 0;
    bool is_lost_ = false;  // the client does not read any more
    // Only with the lock of Server::connections_.
    ServerConnection* previous_ = nullptr;
    ServerConnection* next_ = nullptr;
    bool is_idle_ = false;
};

ServerConnection::ServerConnection(Server& server, net::TcpStream stream)
    : server_(server), stream_(core::move(stream)) {
    (void)stream_.set_no_delay(true);  // otherwise it is only slower
    auto connections = server_.connections_.lock();
    connections->count++;
    next_ = connections->first;
    if (next_)
        next_->previous_ = this;
    connections->first = this;
}

ServerConnection::~ServerConnection() {
    auto connections = server_.connections_.lock();
    connections->count--;
    (previous_ ? previous_->next_ : connections->first) = next_;
    if (next_)
        next_->previous_ = previous_;
    server_.changed_.wake_all();
}

template <class F>
io::Result<usize> ServerConnection::run(F&& function) {
    for (;;) {
        const Instant start = Instant::now();
        const Duration rest =
            deadline_ ? *deadline_ - start : server_.options_.progress_timeout - waited_;
        if (rest <= Duration()) {
            start_transfer();  // there must be time to tell this to the client
            return io::Error(sys::Error(io::ErrorKind::timed_out));
        }
        stream_.set_timeout(rest);
        auto result = function();
        waited_ += start.elapsed();
        if (!result && result.error().is(io::ErrorKind::timed_out))
            continue;  // the time is over, so this decides what it means
        if (result && (count_ += *result) >= server_.options_.progress_bytes) {
            count_ = 0;
            waited_ = Duration();
        }
        return result;
    }
}

bool ServerConnection::start_idle() {
    deadline_ = Instant::now() + server_.options_.idle_timeout;
    auto connections = server_.connections_.lock();
    is_idle_ = true;
    return !server_.is_stopping_.load();
}

void ServerConnection::start_head() {
    deadline_ = Instant::now() + server_.options_.head_timeout;
    auto connections = server_.connections_.lock();
    is_idle_ = false;
}

void ServerConnection::start_transfer() {
    deadline_ = core::none;
    waited_ = Duration();
    count_ = 0;
}

// If a connection is closed while the client still sends, the system tells this to the client,
// which then may never see the answer. So give it a moment.
void ServerConnection::wait_for_end() {
    (void)stream_.finish_writing();
    deadline_ = Instant::now() + time::seconds(1);
    u8 nothing[4096];
    while (read(nothing).value_or(0) > 0) {
    }
}

void ServerConnection::serve(Handler handler) {
    const auto remote = stream_.remote_address();
    if (!remote)
        return;  // it is gone already
    auto certificates = *server_.certificates_.lock();
    if (!certificates) {
        if (serve_all(*this, *this, handler, server_.options_, {*remote, false}, *this) ==
            Ending::unread)
            wait_for_end();
        return;
    }
    start_head();  // the handshake has the same limit as the headers
    const Str protocols[] = {"http/1.1"};
    auto secure = tls::Server::accept(*this, *this, (*certificates)->pointers,
                                      {.protocols = protocols});
    certificates = core::none;  // they can be replaced in the meantime
    if (!secure)
        return wait_for_end();
    const Ending ending =
        serve_all(*secure, *secure, handler, server_.options_, {*remote, true}, *this);
    (void)secure->finish_writing();
    if (ending == Ending::unread)
        wait_for_end();
}

void ServerConnection::refuse() {
    refuse_request(*this, 503);
    wait_for_end();
}

// Server

Server::Server(net::TcpListener listener, const ServerOptions& options, Location at)
    : listener_(core::move(listener)), options_(options) {
    core::check(options.connection_limit > 0 && options.head_limit > 0,
                "a limit of the server is 0", at);
}

Server::~Server() = default;

usize Server::connection_count() const { return connections_.lock()->count; }

void Server::use_tls(Vec<tls::Identity> identities, Location at) {
    core::check(!identities.is_empty(), "a server needs a certificate for TLS", at);
    auto all = sync::Arc<Certificates>::make();
    all->identities = core::move(identities);
    for (const tls::Identity& identity : all->identities)
        all->pointers.push(&identity);
    *certificates_.lock() = core::move(all);
}

void Server::use_tls(tls::Identity identity) {
    Vec<tls::Identity> all;
    all.push(core::move(identity));
    use_tls(core::move(all));
}

void Server::shut_down() {
    is_stopping_.store(true);
    listener_.shut_down();
}

void Server::run(Handler handler) {
    // Some threads more, to tell others that there are too many.
    constexpr usize extra = 8;
    sync::Atomic<usize> active;
    thread::Pool pool(options_.connection_limit + extra);  // waits for its threads first
    while (!is_stopping_.load()) {
        auto stream = listener_.accept();
        if (!stream) {
            // Most likely there are too many open files. Some will be closed soon.
            if (!is_stopping_.load())
                time::sleep(time::milliseconds(50));
            continue;
        }
        const usize others = active.load();
        if (others >= options_.connection_limit + extra)
            continue;
        active.add(1);
        const bool is_welcome = others < options_.connection_limit;
        pool.add([this, handler, is_welcome, &active, stream = *core::move(stream)]() mutable {
            {
                ServerConnection connection(*this, core::move(stream));
                if (is_welcome)
                    connection.serve(handler);
                else
                    connection.refuse();
            }
            active.subtract(1);
        });
    }
    finish_all();
}

// Lets go of those who are only waiting, and then, after some time, of all.
void Server::finish_all() {
    auto connections = connections_.lock();
    for (auto* c = connections->first; c; c = c->next_)
        if (c->is_idle_)
            c->stream_.shut_down();
    auto is_empty = [](const Connections& c) { return c.count == 0; };
    if (changed_.wait_for(connections, options_.shut_down_timeout, is_empty))
        return;
    for (auto* c = connections->first; c; c = c->next_)
        c->stream_.shut_down();
}

}  // namespace http
