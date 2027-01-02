// A client and a server in the same program. tests/interop.py has other clients, and one that breaks
// the rules.
import core;
import collections;
import crypto;
import io;
import net;
import random;
import sys;
import test;
import text;
import thread;
import time;
import tls;
import x509;

using collections::Vec;
using core::Option, core::Span, core::Str, core::u8, core::usize;
using text::String;
using tls::Client, tls::ErrorKind, tls::Identity, tls::Server;

Str root_pem();
Str first_chain_pem();
Str first_key_pem();
Str second_chain_pem();
Str second_key_pem();

static Identity identity(Str chain, Str key) {
    return *Identity::parse(core::bytes_of(chain), core::bytes_of(key));
}
static x509::Roots roots() {
    return *x509::Roots::parse(core::bytes_of(root_pem()), "root");
}

namespace {

// Two ends of a connection
struct Streams {
    net::TcpListener listener = *net::TcpListener::bind({net::IpAddress::local_v4(), 0});
    net::TcpStream client = *net::TcpStream::connect(*listener.local_address());
    net::TcpStream server = *listener.accept();
    Streams() {
        client.set_timeout(time::seconds(20));
        server.set_timeout(time::seconds(20));
    }
};

struct Results {
    tls::Result<Client> client;
    tls::Result<Server> server;
};

}  // namespace

// Lets both agree, each in its thread.
static Results connect(Streams& streams, Str host, Span<const Identity* const> identities,
                       Span<const Str> offered = {}, Span<const Str> known = {}) {
    const auto trusted = roots();
    auto other = thread::spawn([&] {
        auto result = Server::accept(streams.server, streams.server, identities, {.protocols = known});
        if (!result)
            (void)streams.server.finish_writing();
        return result;
    });
    auto client = Client::connect(streams.client, streams.client, host,
                                  {.roots = trusted, .protocols = offered});
    return {core::move(client), other.join()};
}

static test::Case both{"both sides", [] {
    const Identity first = identity(first_chain_pem(), first_key_pem()),
                   second = identity(second_chain_pem(), second_key_pem());
    const Identity* const all[] = {&first, &second};
    for (Str host : {Str("first.example"), Str("x.many.example"), Str("second.example")}) {
        Streams streams;
        auto [client, server] = connect(streams, host, all);
        test::check(client && server);
        test::check(client->version() == tls::Version::tls_1_3);
        test::check(server->version() == tls::Version::tls_1_3);
        test::check(client->cipher() == server->cipher());
        test::check(server->group() == crypto::Group::x25519_mlkem768);
        test::check(client->group() == server->group());
        test::equal(server->protocol(), "");

        const String large = text::repeat("0123456789", 10000);
        auto writer = thread::spawn([&] {
            (void)client->write_text("hello");
            (void)client->write_text(large);
            (void)client->finish_writing();
        });
        test::check(*server->read_text() == text::concat("hello", large));
        writer.join();
        (void)server->write_text("bye");
        (void)server->finish_writing();
        test::equal(*client->read_text(), "bye");
    }
    // An address is not sent, so the client gets the first one that it can use.
    Streams streams;
    const Identity* const only[] = {&second};
    test::check(bool(connect(streams, "127.0.0.1", only).client));
    Streams others;
    auto [client, server] = connect(others, "127.0.0.1", all);
    test::check(client.error().certificate()->kind == x509::ErrorKind::wrong_name);
    test::check(server.error().kind == ErrorKind::refused);
    test::panics([&] { (void)Server::accept(others.server, others.server, Span<const Identity* const>()); },
                 "a server needs an identity");
}};

static test::Case protocols{"both sides: protocols", [] {
    const Identity first = identity(first_chain_pem(), first_key_pem());
    const Identity* const all[] = {&first};
    const Str a[] = {"a", "b"}, b[] = {"c", "b"}, c[] = {"c"};
    struct {
        Span<const Str> offered, known;
        Str result;
    } cases[] = {{a, b, "b"}, {a, {}, ""}, {{}, b, ""}, {b, a, "b"}};
    for (auto& [offered, known, result] : cases) {
        Streams streams;
        auto [client, server] = connect(streams, "first.example", all, offered, known);
        test::equal(client->protocol(), result);
        test::equal(server->protocol(), result);
    }
    Streams streams;
    auto [client, server] = connect(streams, "first.example", all, a, c);
    test::check(client.error().kind == ErrorKind::refused);
    test::equal(client.error().message(), "the server refuses the connection: it has no common protocol");
    test::equal(server.error().message(), "the client has no common protocol");
}};

static test::Case cut{"both sides: the connection is cut", [] {
    const Identity first = identity(first_chain_pem(), first_key_pem());
    const Identity* const all[] = {&first};
    Streams streams;
    auto [client, server] = connect(streams, "first.example", all);
    (void)client->write_text("half");
    u8 buffer[10];
    test::equal(*server->read(buffer), 4u);
    (void)streams.client.finish_writing();
    test::check(server->read(buffer).error().is_unexpected_end());
    test::equal(server->problem()->message(), "the client has cut the connection");
}};

static test::Case files{"identity", [] {
    auto message = [](Str chain, Str key) {
        auto result = Identity::parse(core::bytes_of(chain), core::bytes_of(key));
        return result ? String("good") : String(result.error().message());
    };
    test::equal(message(first_chain_pem(), first_key_pem()), "good");
    test::equal(message(first_chain_pem(), second_key_pem()),
                "the private key does not belong to the first certificate");
    test::equal(message("", first_key_pem()), "there is no certificate");
    test::equal(message(first_chain_pem(), ""), "there is no private key");
    test::equal(message(first_chain_pem().slice(0, 300), first_key_pem()),
                "the file with the certificates is damaged");
    test::equal(message("-----BEGIN CERTIFICATE-----\nAAAA\n-----END CERTIFICATE-----\n", ""),
                "certificate 1: the certificate is not valid");
    test::equal(Identity::load("no/such.pem", "x").error().message(),
                "cannot read 'no/such.pem': file not found");
    test::check(identity(first_chain_pem(), first_key_pem()).certificate().valid_until() >
                4'000'000'000);
}};

// Changes one byte of a real first message, or sends random records. Nothing may crash or wait.
static test::Case garbage{"random clients", [] {
    class Recorder : public io::Writer {
    public:
        io::Result<usize> write(Span<const u8> data) override {
            written.append(data);
            return data.size();
        }
        Vec<u8> written;
    };
    const Identity first = identity(first_chain_pem(), first_key_pem());
    const auto trusted = roots();
    Recorder hello;
    io::MemoryReader nothing(Span<const u8>{});
    const Str protocols[] = {"a"};
    (void)Client::connect(nothing, hello, "first.example", {.roots = trusted, .protocols = protocols});
    random::Generator generator(1);
    Vec<Vec<u8>> messages;
    for (int i = 0; i < 1500; i++) {
        Vec<u8> data = hello.written.clone();
        if (i > 0)
            data[generator.below(i % 2 ? 400 : data.size())] = static_cast<u8>(generator.below(256));
        for (usize k = i > 0 ? generator.below(60) : 0; k > 0; k--)
            data.push(static_cast<u8>(generator.below(256)));
        messages.push(core::move(data));
    }
    // Without optimization this takes seconds.
    constexpr usize threads = 4;
    thread::parallel(threads, [&](usize start) {
        for (usize i = start; i < messages.size(); i += threads) {
            io::MemoryReader reader(messages[i]);
            Recorder answer;
            auto server = Server::accept(reader, answer, first);
            test::check(!server);
            // If the message is not complete, there is nobody who could get an answer.
            test::check(!answer.written.is_empty() || server.error().kind == ErrorKind::connection_lost);
            if (i == 0)
                test::check(server.error().kind == ErrorKind::connection_lost && answer.written.size() > 1000);
        }
    });
}};
