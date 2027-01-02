import core;
import env;
import io;
import net;
import store;
import text;

static constexpr core::Str usage =
    "Usage: store [options]\n"
    "\n"
    "  --listen <address>   Normally 127.0.0.1:7070\n"
    "  --file <path>        Keep the values in this file\n"
    "  --clients <n>        How many can be connected at once; normally 100\n";

static int fail(core::Str message) {
    io::eprintln("store: {}", message);
    return 2;
}

int main() {
    auto arguments = env::arguments();
    net::SocketAddress address{net::IpAddress::local_v4(), 7070};
    core::Str file;
    store::Limits limits;
    for (core::usize i = 0; i < arguments.size(); i++) {
        core::Str name = arguments[i];
        if (name == "--help") {
            io::print("{}", usage);
            return 0;
        }
        if (name != "--listen" && name != "--file" && name != "--clients")
            return fail(text::concat("unknown option ", name));
        if (++i == arguments.size())
            return fail(text::concat(name, " needs a value"));
        if (name == "--file") {
            file = arguments[i];
        } else if (name == "--listen") {
            auto parsed = net::SocketAddress::parse(arguments[i]);
            if (!parsed)
                return fail("the address must be such as 127.0.0.1:7070");
            address = *parsed;
        } else {
            auto number = text::parse<core::usize>(arguments[i]);
            if (!number || *number == 0)
                return fail("--clients needs a number");
            limits.clients = *number;
        }
    }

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
