import core;
import sys;
import test;

using namespace core;
using sys::ErrorKind, sys::SocketAddress, sys::SocketKind;

static constexpr SocketAddress local{{127, 0, 0, 1}};

static test::Case addresses{"parse_address", [] {
    test::check(sys::parse_address("127.0.0.1") == local);
    struct {
        Str text;
        u8 bytes[16];
    } good[] = {
        {"::", {}},
        {"::1", {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}},
        {"1::", {0, 1}},
        {"2001:db8::8:800:200C:417a", {0x20, 1, 0xd, 0xb8, 0, 0, 0, 0, 0, 8, 8, 0, 0x20, 0xc, 0x41, 0x7a}},
        {"1:2:3:4:5:6:7:8", {0, 1, 0, 2, 0, 3, 0, 4, 0, 5, 0, 6, 0, 7, 0, 8}},
        {"1:2:3:4:5:6:7::", {0, 1, 0, 2, 0, 3, 0, 4, 0, 5, 0, 6, 0, 7, 0, 0}},
        {"1:2::3:4:5:6:7", {0, 1, 0, 2, 0, 0, 0, 3, 0, 4, 0, 5, 0, 6, 0, 7}},
        {"::ffff:1.2.3.4", {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff, 1, 2, 3, 4}},
        {"1:2:3:4:5:6:1.2.3.4", {0, 1, 0, 2, 0, 3, 0, 4, 0, 5, 0, 6, 1, 2, 3, 4}},
    };
    for (auto& g : good) {
        auto address = sys::parse_address(g.text);
        test::check(address && address->is_ipv6);
        test::check(address && Span<const u8>(address->ip) == Span<const u8>(g.bytes));
    }
    for (Str wrong : std::initializer_list<Str>{
             "", "1.2.3", "1.2.3.4.5", "1.2.3.256", "1.2.3.04", "1.2.3.4 ", "1.2.3.", "a.b.c.d", ":",
             ":::", "1:2:3:4:5:6:7", "1:2:3:4:5:6:7:8:9", "1::2::3", "12345::", "1:", ":1", "::g",
             "1:2:3:4:5:6:7:8::", "::1:2:3:4:5:6:7:8", "1:2:3:4:5:6:7:1.2.3.4", "::1.2.3", "1:::2"})
        test::check(!sys::parse_address(wrong));
}};

static test::Case streams{"TCP", [] {
    auto listener = *sys::open_socket(SocketKind::stream, false);
    *sys::set_option(listener, sys::SocketOption::reuse_address, true);
    *sys::bind(listener, local);
    *sys::listen(listener);
    auto address = *sys::local_address(listener);
    test::check(address.port != 0);

    auto client = *sys::open_socket(SocketKind::stream, false);
    test::check(sys::send(client, bytes_of("x")).error() == ErrorKind::not_connected ||
                sys::send(client, bytes_of("x")).error() == ErrorKind::broken_pipe);
    *sys::connect(client, address, 5'000'000'000);
    auto [server, remote] = *sys::accept(listener);
    test::check(remote == *sys::local_address(client));
    test::check(*sys::remote_address(client) == address);
    *sys::set_option(client, sys::SocketOption::no_delay, true);

    u8 buffer[100];
    test::equal(*sys::send(client, bytes_of("hello")), 5u);
    test::equal(*sys::receive(server, buffer), 5u);
    test::equal(buffer[4], 'o');
    *sys::shut_down(client, false, true);
    test::equal(*sys::receive(server, buffer), 0u);
    test::equal(*sys::send(server, bytes_of("bye")), 3u);
    test::equal(*sys::receive(client, buffer), 3u);
    *sys::close(client);
    // the first one may still succeed, and the others fail without killing the program
    bool failed = false;
    for (int i = 0; i < 100 && !failed; i++) {
        failed = !sys::send(server, bytes_of("lost"));
        sys::sleep(1'000'000);
    }
    test::check(failed);
    *sys::close(server);
    *sys::close(listener);
    auto late = *sys::open_socket(SocketKind::stream, false);
    test::check(sys::connect(late, address).error() == ErrorKind::connection_refused);
    *sys::close(late);
}};

static test::Case datagrams{"UDP", [] {
    auto a = *sys::open_socket(SocketKind::datagram, false), b = *sys::open_socket(SocketKind::datagram, false);
    *sys::bind(a, local);
    *sys::bind(b, local);
    auto a_address = *sys::local_address(a), b_address = *sys::local_address(b);
    test::check(sys::bind(*sys::open_socket(SocketKind::datagram, false), a_address).error() ==
                ErrorKind::address_in_use);
    test::equal(*sys::send_to(a, bytes_of("packet"), b_address), 6u);
    u8 buffer[3];
    auto received = *sys::receive_from(b, buffer);
    test::equal(received.size, 3u);
    test::check(received.from == a_address);
    *sys::close(a);
    *sys::close(b);
}};

static test::Case names{"lookup_host", [] {
    SocketAddress found[10];
    usize count = *sys::lookup_host("localhost", found);
    bool has_local = false;
    for (usize i = 0; i < count; i++)
        has_local |= found[i] == local;
    test::check(has_local);
    test::equal(*sys::lookup_host("LocalHost", Span(found).slice(0, 1)), 1u);
    test::check(sys::lookup_host("", found).error() == ErrorKind::host_not_found);
    test::check(sys::lookup_host("a..b", found).error() == ErrorKind::host_not_found);
}};
