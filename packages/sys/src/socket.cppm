// Connections to other computers.
export module sys:socket;

import core;
import :error;
import :file;

export namespace sys {

using core::Option, core::u16, core::u32;

// Where packets go.
struct SocketAddress {
    u8 ip[16] = {};  // for IPv4, only the first 4
    bool is_ipv6 = false;
    u16 port = 0;
    u32 scope = 0;  // the number of the network interface, for IPv6 addresses that need one
    friend constexpr bool operator==(const SocketAddress&, const SocketAddress&) = default;
};

// Reads an IP address such as "127.0.0.1" or "::1". The port is 0.
Option<SocketAddress> parse_address(Str text);

enum class SocketKind : u8 {
    stream,    // TCP
    datagram,  // UDP
};

// Sockets are closed with `close`, and `set_nonblocking` and `poll` work for them too. Writing to one whose other side is gone is an error, and
// never kills the program.
Result<Handle> open_socket(SocketKind kind, bool is_ipv6);
// Fails with "timed out" after this time in nanoseconds. A negative time means as long as the
// system tries, often more than a minute.
Result<void> connect(Handle socket, const SocketAddress& address, i64 timeout = -1);
Result<void> bind(Handle socket, const SocketAddress& address);
// From now on others can connect. The system keeps at most `backlog` of them until `accept`.
Result<void> listen(Handle socket, int backlog = 128);

struct Accepted {
    Handle socket;
    SocketAddress remote;
};
// Waits for the next connection.
Result<Accepted> accept(Handle socket);

Result<usize> send(Handle socket, Span<const u8> data);
// Returns 0 if the other side will not send more.
Result<usize> receive(Handle socket, Span<u8> buffer);

// For datagrams
Result<usize> send_to(Handle socket, Span<const u8> data, const SocketAddress& address);
struct Received {
    usize size;  // what does not fit into the buffer is lost
    SocketAddress from;
};
Result<Received> receive_from(Handle socket, Span<u8> buffer);

// Ends the connection in one direction, or in both. The socket must still be closed.
Result<void> shut_down(Handle socket, bool reading, bool writing);

Result<SocketAddress> local_address(Handle socket);
Result<SocketAddress> remote_address(Handle socket);

enum class SocketOption : u8 {
    reuse_address,  // bind to a port that was in use until a moment ago
    broadcast,      // send to all computers of a network
    no_delay,       // send small pieces at once
    only_ipv6,      // do not accept IPv4 through an IPv6 socket
};
Result<void> set_option(Handle socket, SocketOption option, bool value);

// Finds the addresses of a computer by its name, and returns how many there are. The ports are
// 0. Those that should be tried first come first. Fails with "host not found" if there are none.
//
// On macOS this asks the system. On Linux it reads /etc/hosts, and then asks the servers in
// /etc/resolv.conf; other ways to find names, which the C library supports, do not work.
Result<usize> lookup_host(Str name, Span<SocketAddress> results);

}  // namespace sys
