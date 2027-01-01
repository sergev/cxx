// Sockets on Linux.
module sys;

import core;
import :system;

namespace sys {

enum { socket_level = 1, tcp_level = 6, ipv6_level = 41 };

struct RawAddress {
    u16 family;
    u16 port;     // the upper byte first
    u8 ipv4[4];   // not used for IPv6
    u8 ipv6[16];
    u32 scope;
    u32 size() const { return family == 10 ? 28 : 16; }
};
static_assert(sizeof(RawAddress) == 28);

static RawAddress encode(const SocketAddress& address) {
    RawAddress raw{};
    raw.family = address.is_ipv6 ? 10 : 2;
    raw.port = __builtin_bswap16(address.port);
    __builtin_memcpy(address.is_ipv6 ? raw.ipv6 : raw.ipv4, address.ip, address.is_ipv6 ? 16 : 4);
    raw.scope = address.scope;
    return raw;
}

static SocketAddress decode(const RawAddress& raw) {
    SocketAddress address;
    address.is_ipv6 = raw.family == 10;
    address.port = __builtin_bswap16(raw.port);
    __builtin_memcpy(address.ip, address.is_ipv6 ? raw.ipv6 : raw.ipv4, address.is_ipv6 ? 16 : 4);
    address.scope = address.is_ipv6 ? raw.scope : 0;
    return address;
}

static Result<void> without_value(const Result<long>& result) {
    if (!result)
        return result.error();
    return {};
}

static constexpr int close_on_exec = 0x80000;

Result<Handle> open_socket(SocketKind kind, bool is_ipv6) {
    return call(Call::socket, is_ipv6 ? 10 : 2,
                (kind == SocketKind::stream ? 1 : 2) | close_on_exec, 0)
        .map([](long number) { return Handle{static_cast<i32>(number)}; });
}

Result<void> start_connecting(Handle socket, const SocketAddress& address) {
    RawAddress raw = encode(address);
    return without_value(call(Call::connect, socket.number, &raw, raw.size()));
}

Result<void> take_socket_error(Handle socket) {
    constexpr int get_error = 4;
    i32 error = 0;
    u32 size = sizeof error;
    if (auto r = call(Call::getsockopt, socket.number, socket_level, get_error, &error, &size); !r)
        return r.error();
    if (error != 0)
        return error_from(error);
    return {};
}

Result<void> bind(Handle socket, const SocketAddress& address) {
    RawAddress raw = encode(address);
    return without_value(call(Call::bind, socket.number, &raw, raw.size()));
}

Result<void> listen(Handle socket, int backlog) {
    return without_value(call(Call::listen, socket.number, backlog));
}

Result<Accepted> accept(Handle socket) {
    RawAddress raw{};
    u32 size = sizeof raw;
    return call(Call::accept4, socket.number, &raw, &size, close_on_exec).map([&](long number) {
        return Accepted{Handle{static_cast<i32>(number)}, decode(raw)};
    });
}

static constexpr int no_signal = 0x4000;

Result<usize> send(Handle socket, Span<const u8> data) {
    return call(Call::sendto, socket.number, data.data(), static_cast<long>(data.size()), no_signal, 0, 0)
        .map([](long n) { return usize(n); });
}

Result<usize> receive(Handle socket, Span<u8> buffer) {
    return call(Call::recvfrom, socket.number, buffer.data(), static_cast<long>(buffer.size()), 0, 0, 0)
        .map([](long n) { return usize(n); });
}

Result<usize> send_to(Handle socket, Span<const u8> data, const SocketAddress& address) {
    RawAddress raw = encode(address);
    return call(Call::sendto, socket.number, data.data(), static_cast<long>(data.size()), no_signal,
                &raw, raw.size())
        .map([](long n) { return usize(n); });
}

Result<Received> receive_from(Handle socket, Span<u8> buffer) {
    RawAddress raw{};
    u32 size = sizeof raw;
    return call(Call::recvfrom, socket.number, buffer.data(), static_cast<long>(buffer.size()), 0,
                &raw, &size)
        .map([&](long n) { return Received{usize(n), decode(raw)}; });
}

Result<void> shut_down(Handle socket, bool reading, bool writing) {
    if (!reading && !writing)
        return {};
    return without_value(
        call(Call::shutdown, socket.number, reading && writing ? 2 : writing ? 1 : 0));
}

Result<SocketAddress> local_address(Handle socket) {
    RawAddress raw{};
    u32 size = sizeof raw;
    return call(Call::getsockname, socket.number, &raw, &size).map([&](long) { return decode(raw); });
}

Result<SocketAddress> remote_address(Handle socket) {
    RawAddress raw{};
    u32 size = sizeof raw;
    return call(Call::getpeername, socket.number, &raw, &size).map([&](long) { return decode(raw); });
}

Result<void> set_option(Handle socket, SocketOption option, bool value) {
    int level = socket_level, name = 0;
    switch (option) {
    case SocketOption::reuse_address: name = 2; break;
    case SocketOption::broadcast: name = 6; break;
    case SocketOption::no_delay: level = tcp_level; name = 1; break;
    case SocketOption::only_ipv6: level = ipv6_level; name = 26; break;
    }
    i32 number = value;
    return without_value(call(Call::setsockopt, socket.number, level, name, &number, 4));
}

}  // namespace sys
