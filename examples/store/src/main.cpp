import core;
import cli;
import io;
import net;
import store;
import text;

static int fail(core::Str message) {
    io::eprintln("store: {}", message);
    return 2;
}

int main() {
    net::SocketAddress address{net::IpAddress::local_v4(), 7070};
    text::String file;
    store::Limits limits;
    cli::Parser parser("store", "Keeps values for other programs.");
    parser.option("--listen <address>", address, "Where clients can connect");
    parser.option("--file <path>", file, "Keep the values in this file");
    parser.option("--clients <n>", cli::between(limits.clients, 1, 100'000),
                  "How many can be connected at once");
    if (auto status = parser.run())
        return *status;

    store::Table table;
    core::Option<store::Journal> journal;
    if (!file.is_empty()) {
        auto opened = store::Journal::open(file, table);
        if (!opened)
            return fail(opened.error());
        journal = *core::move(opened);
    }
    auto listener = net::TcpListener::bind(address);
    if (!listener) {
        io::eprintln("store: cannot listen at {}: {}", address, listener.error());
        return 1;
    }
    store::Server server(*core::move(listener), core::move(table), core::move(journal), limits);
    io::println("listening at {}", *server.address());
    (void)io::stdout().flush();
    if (auto r = server.run(); !r) {
        io::eprintln("store: {}", r.error());
        return 1;
    }
    return 0;
}
