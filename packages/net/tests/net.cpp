import core;
import collections;
import fmt;
import io;
import net;
import test;
import text;
import thread;
import time;

using namespace core;
using collections::Set, collections::Vec;
using io::ErrorKind;
using net::IpAddress, net::SocketAddress, net::TcpListener, net::TcpStream, net::UdpSocket;
using text::String;

static_assert(IpAddress::local_v4().is_local() && !IpAddress::any_v6().is_local());

static test::Case addresses{"IpAddress", [] {
    for (Str same : std::initializer_list<Str>{
             "0.0.0.0", "192.0.2.255", "::", "::1", "1::", "2001:db8::1", "1:2:3:4:5:6:7:8",
             "1:0:0:2::3", "1:2:3:4:5:6:0:8", "::ffff:1.2.3.4", "fe80::abcd:0:0:12"})
        test::equal(fmt::format("{}", *IpAddress::parse(same)), same);
    test::equal(fmt::format("{}", *IpAddress::parse("2001:DB8:0:0:0:0:0:01")), "2001:db8::1");
    test::equal(fmt::format("{}", *IpAddress::parse("1:0:0:2:0:0:0:3")), "1:0:0:2::3");
    test::check(!IpAddress::parse("localhost") && !IpAddress::parse(""));
    test::check(IpAddress::v4(10, 1, 2, 3).is_private() && IpAddress::v4(172, 31, 0, 1).is_private());
    test::check(!IpAddress::v4(172, 32, 0, 1).is_private() && IpAddress::parse("fd00::1")->is_private());
    test::check(IpAddress::v4(224, 0, 0, 1).is_multicast() && IpAddress::parse("ff02::1")->is_multicast());
    test::check(IpAddress::v4(2, 0, 0, 1) < IpAddress::v4(10, 0, 0, 0));
    test::check(IpAddress::v4(255, 0, 0, 1) < IpAddress::any_v6());
    Set<IpAddress> set{IpAddress::local_v4(), IpAddress::local_v6(), IpAddress::local_v4()};
    test::equal(set.size(), 2u);
}};

static test::Case socket_addresses{"SocketAddress", [] {
    for (Str same : std::initializer_list<Str>{"1.2.3.4:80", "[::1]:65535", "[fe80::1%4]:0"})
        test::equal(fmt::format("{}", *SocketAddress::parse(same)), same);
    for (Str wrong : std::initializer_list<Str>{"1.2.3.4", "1.2.3.4:", "1.2.3.4:65536", "1.2.3.4:+1",
                                                "::1:80", "[1.2.3.4]:80", "[::1]80", "[::1%x]:80", "x:1"})
        test::check(!SocketAddress::parse(wrong));
}};

static TcpListener listen_locally() {
    return *TcpListener::bind({IpAddress::local_v4(), 0});
}

static test::Case tcp{"TcpStream and TcpListener", [] {
    auto listener = listen_locally();
    u16 port = listener.local_address()->port;
    // sends everything back in capital letters
    auto server = thread::spawn([&] {
        for (int i = 0; i < 2; i++) {
            auto stream = *listener.accept();
            io::BufferedReader reader(stream);
            io::BufferedWriter writer(stream);
            String line;
            while (*reader.read_line(line)) {
                String upper;
                for (char c : line.as_str())
                    upper.push(c >= 'a' && c <= 'z' ? static_cast<char>(c - 32) : c);
                *writer.print("{}\n", upper);
                *writer.flush();
            }
        }
    });
    for (Str host : std::initializer_list<Str>{"127.0.0.1", "localhost"}) {
        auto client = *TcpStream::connect(host, port, time::seconds(5));
        *client.set_no_delay(true);
        test::equal(client.remote_address()->port, port);
        test::check(client.local_address()->ip.is_local());
        *client.write_text("hello\n");
        u8 answer[6];
        *client.read_exact(answer);
        test::equal(answer[0], 'H');
        *client.write_text("more\nlines");
        *client.finish_writing();
        test::equal(*client.read_text(), "MORE\nLINES\n");
    }
    server.join();
    test::check(TcpListener::bind({IpAddress::local_v4(), port}).error().is(ErrorKind::address_in_use));
    { auto closed = core::move(listener); }
    test::check(TcpStream::connect("127.0.0.1", port).error().is(ErrorKind::connection_refused));
}};

static test::Case timeouts{"timeouts", [] {
    auto listener = listen_locally();
    auto limit = time::milliseconds(20);
    listener.set_timeout(limit);
    test::check(listener.accept().error().is(ErrorKind::timed_out));
    auto client = *TcpStream::connect(*listener.local_address());
    auto server = *listener.accept();
    client.set_timeout(limit);
    u8 buffer[10];
    auto start = time::Instant::now();
    test::check(client.read(buffer).error().is(ErrorKind::timed_out));
    test::check(start.elapsed() >= limit);
    // nobody reads, so at some point there is no more room
    auto large = Vec<u8>::filled(1 << 20, 7);
    io::Result<void> result;
    for (int i = 0; i < 100 && result; i++)
        result = client.write_all(large);
    test::check(!result && result.error().is(ErrorKind::timed_out));
    client.set_timeout(core::none);
    *server.write_text("x");
    test::equal(*client.read(buffer), 1u);
}};

static test::Case ending{"shut_down", [] {
    auto listener = listen_locally();
    auto client = *TcpStream::connect(*listener.local_address());
    auto server = *listener.accept();
    for (auto timeout : {Option<time::Duration>(), Option<time::Duration>(time::minutes(1))}) {
        auto other = listen_locally();
        other.set_timeout(timeout);
        // Several threads wait, and all of them must stop.
        auto waiting = [&] { return other.accept().error().is(ErrorKind::canceled); };
        auto first = thread::spawn(waiting), second = thread::spawn(waiting);
        time::sleep(time::milliseconds(20));
        other.shut_down();
        test::check(first.join() && second.join());
        test::check(waiting());
    }
    server.set_timeout(time::minutes(1));
    for (TcpStream* stream : {&client, &server}) {
        auto reading = thread::spawn([&] {
            u8 buffer[10];
            auto count = stream->read(buffer);
            return count && *count == 0;
        });
        time::sleep(time::milliseconds(20));
        stream->shut_down();
        test::check(reading.join());
        test::check(stream->write_text("x").error().is(ErrorKind::broken_pipe));
        stream->shut_down();
    }
}};

static test::Case stop_receiving{"shut_down of a UdpSocket", [] {
    auto socket = *UdpSocket::bind({IpAddress::local_v4(), 0});
    auto waiting = [&] {
        u8 buffer[10];
        return socket.receive_from(buffer).error().is(ErrorKind::canceled);
    };
    auto first = thread::spawn(waiting), second = thread::spawn(waiting);
    time::sleep(time::milliseconds(20));
    socket.shut_down();
    test::check(first.join() && second.join());
    test::check(waiting());
    // Sending is still possible.
    test::check(bool(socket.send_to(core::bytes_of("x"), *socket.local_address())));
}};

static test::Case stop_writing{"shut_down while writing", [] {
    auto listener = listen_locally();
    auto client = *TcpStream::connect(*listener.local_address());
    auto server = *listener.accept();
    auto writing = thread::spawn([&] {
        auto block = Vec<u8>::filled(1 << 20, 7);
        for (;;)
            if (auto r = client.write_all(block); !r)
                return r.error().is(ErrorKind::broken_pipe);
    });
    time::sleep(time::milliseconds(50));
    client.shut_down();
    test::check(writing.join());
}};

static test::Case large{"many bytes in both directions", [] {
    auto listener = listen_locally();
    auto send = [](TcpStream& stream) {
        u32 value = 1;
        for (int i = 0; i < 200; i++) {
            u8 block[10007];
            for (u8& b : block)
                b = static_cast<u8>((value = value * 1103515245 + 12345) >> 16);
            *stream.write_all(block);
        }
        *stream.finish_writing();
    };
    auto check = [](TcpStream& stream) {
        u32 value = 1;
        usize size = 0;
        bool ok = true;
        u8 buffer[8192];
        while (usize count = *stream.read(buffer)) {
            for (u8 b : Span(buffer).slice(0, count))
                ok = ok && b == static_cast<u8>((value = value * 1103515245 + 12345) >> 16);
            size += count;
        }
        test::check(ok);
        test::equal(size, 200u * 10007);
    };
    auto client = *TcpStream::connect(*listener.local_address());
    auto server = *listener.accept();
    thread::parallel(4, [&](usize i) {
        TcpStream& stream = i < 2 ? client : server;
        i % 2 == 0 ? send(stream) : check(stream);
    });
}};

static test::Case udp{"UdpSocket", [] {
    auto a = *UdpSocket::bind({IpAddress::local_v4(), 0}), b = *UdpSocket::bind({IpAddress::local_v4(), 0});
    *a.send_to(core::bytes_of("question"), *b.local_address());
    u8 buffer[100];
    auto received = *b.receive_from(buffer);
    test::equal(received.size, 8u);
    test::check(received.from == *a.local_address());
    *b.send_to({}, received.from);
    test::equal(a.receive_from(buffer)->size, 0u);
    a.set_timeout(time::milliseconds(10));
    test::check(a.receive_from(buffer).error().is(ErrorKind::timed_out));
    test::check(bool(a.set_broadcast(true)));
}};

static test::Case names{"lookup", [] {
    bool found = false;
    for (IpAddress address : *net::lookup("localhost"))
        found = found || address == IpAddress::local_v4();
    test::check(found);
    test::equal((*net::lookup("192.0.2.1"))[0], IpAddress::v4(192, 0, 2, 1));
    test::check(net::lookup("").error().is(ErrorKind::host_not_found));
}};
