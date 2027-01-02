// Sends everything back that a client sends.
//
//   server <address> <certificates> <key> [<certificates> <key>]...
//
// The files have the form PEM. Shows what was agreed on with each client, or what went wrong, on
// standard error. With port 0, the system chooses one, and the first line of the output has it.
// Without arguments it does nothing.
import core;
import alloc;
import collections;
import crypto;
import env;
import io;
import net;
import text;
import thread;
import time;
import tls;

using core::Str, core::usize;

static io::Result<void> echo(tls::Server& client) {
    core::u8 buffer[20000];
    for (;;) {
        auto size = client.read(buffer);
        if (!size)
            return size.error();
        if (*size == 0)
            return client.finish_writing();
        if (auto r = client.write_all(core::Span<const core::u8>(buffer, *size)); !r)
            return r;
    }
}

int main() {
    auto arguments = env::arguments();
    if (arguments.size() < 3 || arguments.size() % 2 == 0) {
        io::println("usage: server <address> <certificates> <key> [<certificates> <key>]...");
        return 0;
    }
    collections::Vec<alloc::Box<tls::Identity>> own;
    collections::Vec<const tls::Identity*> identities;
    for (usize i = 1; i < arguments.size(); i += 2) {
        auto identity = tls::Identity::load(arguments[i], arguments[i + 1]);
        if (!identity) {
            io::eprintln("error: {}", identity.error());
            return 1;
        }
        own.push(alloc::Box<tls::Identity>::make(*core::move(identity)));
        identities.push(&*own[own.size() - 1]);
    }
    auto address = net::SocketAddress::parse(arguments[0]);
    if (!address) {
        io::eprintln("error: the address is not valid");
        return 1;
    }
    auto listener = net::TcpListener::bind(*address);
    if (!listener) {
        io::eprintln("error: {}", listener.error());
        return 1;
    }
    io::println("{}", *listener->local_address());
    (void)io::stdout().flush();

    thread::Pool pool(16);
    for (;;) {
        auto stream = listener->accept();
        if (!stream)
            continue;
        pool.add([&identities, stream = *core::move(stream)]() mutable {
            stream.set_timeout(time::seconds(10));
            const Str protocols[] = {"http/1.1", "echo"};
            auto client = tls::Server::accept(stream, stream, identities, {.protocols = protocols});
            if (!client)
                return io::eprintln("error: {}", client.error());
            io::eprintln("{}, {}, {}, '{}'", tls::name(client->version()),
                         crypto::name(client->cipher()), crypto::name(client->group()),
                         client->protocol());
            if (auto r = echo(*client); !r) {
                auto problem = client->problem();
                io::eprintln("error: {}", problem ? problem->message() : r.error().message());
            }
        });
    }
}
