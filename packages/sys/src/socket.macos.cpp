// Sockets on macOS.
module sys;

import core;
import :system;

namespace sys {

enum { socket_level = 0xffff, tcp_level = 6, ipv6_level = 41 };

static RawAddress encode(const SocketAddress& address) {
    RawAddress raw{};
    raw.size = static_cast<u8>(address.is_ipv6 ? 28 : 16);
    raw.family = static_cast<u8>(address.is_ipv6 ? 30 : 2);
    raw.port = __builtin_bswap16(address.port);
    __builtin_memcpy(address.is_ipv6 ? raw.ipv6 : raw.ipv4, address.ip, address.is_ipv6 ? 16 : 4);
    raw.scope = address.scope;
    return raw;
}

static SocketAddress decode(const RawAddress& raw) {
    SocketAddress address;
    address.is_ipv6 = raw.family == 30;
    address.port = __builtin_bswap16(raw.port);
    __builtin_memcpy(address.ip, address.is_ipv6 ? raw.ipv6 : raw.ipv4, address.is_ipv6 ? 16 : 4);
    address.scope = address.is_ipv6 ? raw.scope : 0;
    return address;
}

static Result<void> without_value(const Result<int>& result) {
    if (!result)
        return result.error();
    return {};
}

static void prepare(int socket) {
    constexpr int close_on_exec = 1, set_descriptor_flags = 2, no_signal = 0x1022, on = 1;
    (void)fcntl(socket, set_descriptor_flags, close_on_exec);
    (void)setsockopt(socket, socket_level, no_signal, &on, sizeof on);
}

Result<Handle> open_socket(SocketKind kind, bool is_ipv6) {
    int socket = ::socket(is_ipv6 ? 30 : 2, kind == SocketKind::stream ? 1 : 2, 0);
    if (socket == -1)
        return error_from(*__error());
    prepare(socket);
    return Handle{socket};
}

Result<void> start_connecting(Handle socket, const SocketAddress& address) {
    RawAddress raw = encode(address);
    if (::connect(socket.number, &raw, raw.size) == -1)
        return error_from(*__error());
    return {};
}

Result<void> take_socket_error(Handle socket) {
    constexpr int get_error = 0x1007;
    int error = 0;
    u32 size = sizeof error;
    if (getsockopt(socket.number, socket_level, get_error, &error, &size) == -1)
        return error_from(*__error());
    if (error != 0)
        return error_from(error);
    return {};
}

Result<void> bind(Handle socket, const SocketAddress& address) {
    RawAddress raw = encode(address);
    return without_value(call([&] { return ::bind(socket.number, &raw, raw.size); }));
}

Result<void> listen(Handle socket, int backlog) {
    return without_value(call([&] { return ::listen(socket.number, backlog); }));
}

Result<Accepted> accept(Handle socket) {
    RawAddress raw{};
    u32 size = sizeof raw;
    return call([&] { return ::accept(socket.number, &raw, &size); }).map([&](int number) {
        prepare(number);
        (void)set_nonblocking(Handle{number}, false);  // which it has from the listening one
        return Accepted{Handle{number}, decode(raw)};
    });
}

Result<usize> send(Handle socket, Span<const u8> data) {
    return call([&] { return sendto(socket.number, data.data(), data.size(), 0, nullptr, 0); })
        .map([](isize n) { return usize(n); });
}

Result<usize> receive(Handle socket, Span<u8> buffer) {
    return call([&] {
        return recvfrom(socket.number, buffer.data(), buffer.size(), 0, nullptr, nullptr);
    }).map([](isize n) { return usize(n); });
}

Result<usize> send_to(Handle socket, Span<const u8> data, const SocketAddress& address) {
    RawAddress raw = encode(address);
    return call([&] { return sendto(socket.number, data.data(), data.size(), 0, &raw, raw.size); })
        .map([](isize n) { return usize(n); });
}

Result<Received> receive_from(Handle socket, Span<u8> buffer) {
    RawAddress raw{};
    u32 size = sizeof raw;
    return call([&] {
        return recvfrom(socket.number, buffer.data(), buffer.size(), 0, &raw, &size);
    }).map([&](isize n) { return Received{usize(n), decode(raw)}; });
}

Result<void> shut_down(Handle socket, bool reading, bool writing) {
    if (!reading && !writing)
        return {};
    int how = reading && writing ? 2 : writing ? 1 : 0;
    return without_value(call([&] { return shutdown(socket.number, how); }));
}

Result<SocketAddress> local_address(Handle socket) {
    RawAddress raw{};
    u32 size = sizeof raw;
    return call([&] { return getsockname(socket.number, &raw, &size); }).map([&](int) {
        return decode(raw);
    });
}

Result<SocketAddress> remote_address(Handle socket) {
    RawAddress raw{};
    u32 size = sizeof raw;
    return call([&] { return getpeername(socket.number, &raw, &size); }).map([&](int) {
        return decode(raw);
    });
}

Result<void> set_option(Handle socket, SocketOption option, bool value) {
    int level = socket_level, name = 0, number = value;
    switch (option) {
    case SocketOption::reuse_address: name = 4; break;
    case SocketOption::broadcast: name = 0x20; break;
    case SocketOption::no_delay: level = tcp_level; name = 1; break;
    case SocketOption::only_ipv6: level = ipv6_level; name = 27; break;
    }
    return without_value(call([&] {
        return setsockopt(socket.number, level, name, &number, sizeof number);
    }));
}

Result<usize> lookup_host(Str name, Span<SocketAddress> results) {
    char text[256];
    if (name.is_empty() || name.size() >= sizeof text)
        return Error(ErrorKind::host_not_found);
    for (usize i = 0; i < name.size(); i++) {
        text[i] = name[i];
        if (text[i] == '\0')
            return Error(ErrorKind::host_not_found);
    }
    text[name.size()] = '\0';
    AddressInfo hints{};
    hints.kind = 1;  // otherwise each address comes several times
    AddressInfo* list = nullptr;
    if (int code = getaddrinfo(text, nullptr, &hints, &list)) {
        constexpr int try_again = 2, system_error = 11;
        if (code == system_error)
            return error_from(*__error());
        return Error(code == try_again ? ErrorKind::timed_out : ErrorKind::host_not_found);
    }
    usize count = 0;
    for (AddressInfo* i = list; i && count < results.size(); i = i->next)
        if (i->family == 2 || i->family == 30)
            results[count++] = decode(*i->address);
    freeaddrinfo(list);
    if (count == 0)
        return Error(ErrorKind::host_not_found);
    return count;
}

}  // namespace sys
