module net;

import core;
import io;
import sys;
import time;

static io::Result<Socket> open(sys::SocketKind kind, const net::SocketAddress& address) {
    auto handle = sys::open_socket(kind, address.ip.is_ipv6());
    if (!handle)
        return io::Error(handle.error());
    return Socket(*handle);
}

static io::Result<net::SocketAddress> convert_address(const sys::Result<sys::SocketAddress>& address) {
    if (!address)
        return io::Error(address.error());
    return from_sys(*address);
}

namespace net {

Result<TcpStream> TcpStream::connect(const SocketAddress& address, Option<Duration> timeout) {
    auto socket = open(sys::SocketKind::stream, address);
    if (!socket)
        return socket.error();
    i64 limit = timeout ? core::max(timeout->to_nanoseconds(), 0) : -1;
    if (auto r = sys::connect(socket->handle(), to_sys(address), limit); !r)
        return io::Error(r.error());
    return TcpStream(*core::move(socket));
}

Result<TcpStream> TcpStream::connect(Str host, u16 port, Option<Duration> timeout) {
    auto addresses = lookup_with_port(host, port);
    if (!addresses)
        return addresses.error();
    io::Error last = sys::Error(io::ErrorKind::host_not_found);
    for (const SocketAddress& address : *addresses) {
        auto stream = connect(address, timeout);
        if (stream)
            return stream;
        last = stream.error();
    }
    return last;
}

Result<usize> TcpStream::read(Span<u8> buffer) {
    if (buffer.is_empty())
        return 0;
    return socket_.run(false, [&] { return sys::receive(socket_.handle(), buffer); });
}

Result<usize> TcpStream::write(Span<const u8> data) {
    return socket_.run(true, [&] { return sys::send(socket_.handle(), data); });
}

Result<void> TcpStream::finish_writing() {
    return convert(sys::shut_down(socket_.handle(), false, true));
}

void TcpStream::shut_down() {
    // One after the other: if one direction has ended already, macOS does nothing for both. So errors
    // mean that there is nothing to end.
    (void)sys::shut_down(socket_.handle(), false, true);
    (void)sys::shut_down(socket_.handle(), true, false);
}

Result<void> TcpStream::set_no_delay(bool no_delay) {
    return convert(sys::set_option(socket_.handle(), sys::SocketOption::no_delay, no_delay));
}

Result<SocketAddress> TcpStream::local_address() const {
    return convert_address(sys::local_address(socket_.handle()));
}
Result<SocketAddress> TcpStream::remote_address() const {
    return convert_address(sys::remote_address(socket_.handle()));
}

Result<TcpListener> TcpListener::bind(const SocketAddress& address) {
    auto socket = open(sys::SocketKind::stream, address);
    if (!socket)
        return socket.error();
    sys::Handle handle = socket->handle();
    // A server that is started again must not wait until its old connections are forgotten.
    if (auto r = sys::set_option(handle, sys::SocketOption::reuse_address, true); !r)
        return io::Error(r.error());
    if (auto r = sys::bind(handle, to_sys(address)); !r)
        return io::Error(r.error());
    if (auto r = sys::listen(handle); !r)
        return io::Error(r.error());
    // Only `Signal::wait` may wait: the connection may be gone again, or another thread may have it.
    if (auto r = sys::set_nonblocking(handle, true); !r)
        return io::Error(r.error());
    auto stop = Signal::create();
    if (!stop)
        return stop.error();
    return TcpListener(*core::move(socket), *core::move(stop));
}

Result<TcpStream> TcpListener::accept() {
    for (;;) {
        if (auto r = stop_.wait(socket_.handle(), timeout_); !r)
            return r.error();
        auto accepted = sys::accept(socket_.handle());
        if (accepted)
            return TcpStream(Socket(accepted->socket));
        if (accepted.error() != io::ErrorKind::would_block)
            return io::Error(accepted.error());
    }
}

Result<SocketAddress> TcpListener::local_address() const {
    return convert_address(sys::local_address(socket_.handle()));
}

// UDP

Result<UdpSocket> UdpSocket::bind(const SocketAddress& address) {
    auto socket = open(sys::SocketKind::datagram, address);
    if (!socket)
        return socket.error();
    if (auto r = sys::bind(socket->handle(), to_sys(address)); !r)
        return io::Error(r.error());
    // Only `Signal::wait` may wait: another thread may take the packet, or its checksum may be wrong.
    if (auto r = sys::set_nonblocking(socket->handle(), true); !r)
        return io::Error(r.error());
    auto stop = Signal::create();
    if (!stop)
        return stop.error();
    return UdpSocket(*core::move(socket), *core::move(stop));
}

Result<void> UdpSocket::send_to(Span<const u8> data, const SocketAddress& address) {
    for (;;) {
        auto count = sys::send_to(socket_.handle(), data, to_sys(address));
        if (count)
            return {};
        if (count.error() != io::ErrorKind::would_block)
            return io::Error(count.error());
        // The system has too many packets to send. This passes soon.
        sys::PollItem items[] = {{socket_.handle(), false, true}};
        if (auto ready = sys::poll(items); !ready)
            return io::Error(ready.error());
    }
}

Result<UdpSocket::Received> UdpSocket::receive_from(Span<u8> buffer) {
    for (;;) {
        if (auto r = stop_.wait(socket_.handle(), timeout_); !r)
            return r.error();
        auto received = sys::receive_from(socket_.handle(), buffer);
        if (received)
            return Received{received->size, from_sys(received->from)};
        if (received.error() != io::ErrorKind::would_block)
            return io::Error(received.error());
    }
}

Result<void> UdpSocket::set_broadcast(bool broadcast) {
    return convert(sys::set_option(socket_.handle(), sys::SocketOption::broadcast, broadcast));
}

Result<SocketAddress> UdpSocket::local_address() const {
    return convert_address(sys::local_address(socket_.handle()));
}

}  // namespace net
