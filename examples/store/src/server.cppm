// The network side.
export module store:server;

import core;
import io;
import net;
import sync;
import text;
import time;
import :journal;
import :table;

export namespace store {

struct Limits {
    usize clients = 100;
    time::Duration idle = time::minutes(5);  // a client that says nothing for so long is dropped
};

class Server {
public:
    Server(net::TcpListener listener, Table table, Option<Journal> journal, Limits limits)
        : listener_(core::move(listener)),
          data_(Data{core::move(table), core::move(journal)}),
          limits_(limits) {}
    Server(const Server&) = delete;

    // Serves clients until one of them asks for the end.
    io::Result<void> run();
    // Ends `run`. Any thread may call this.
    void stop();
    io::Result<net::SocketAddress> address() const { return listener_.local_address(); }

    // The answer to one request, without the end of the line.
    String answer(Str request);

private:
    struct Data {
        Table table{};
        Option<Journal> journal{};
    };
    void serve(net::TcpStream& client);
    String change(Str command, Str key, Str rest);

    net::TcpListener listener_;
    sync::SharedMutex<Data> data_;  // most requests only read
    Limits limits_;
    sync::Atomic<bool> is_stopping_;
    sync::Atomic<u32> connected_;
    sync::Atomic<u64> requests_;
    time::Instant start_ = time::Instant::now();
};

}  // namespace store
