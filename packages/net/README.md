# net

Addresses, TCP and UDP. Nothing here is encrypted; for that see [`tls`](../tls/README.md).

```toml
[dependencies]
net = "0.1"
```

```cpp
import io;
import net;
import thread;

int main() {
    auto listener = net::TcpListener::bind({net::IpAddress::local_v4(), 0});
    if (!listener)
        return 1;
    auto server = thread::spawn([&] {
        if (auto client = listener->accept())
            (void)client->write_text("welcome\n");
    });
    auto stream = net::TcpStream::connect(*listener->local_address());
    if (!stream)
        return 1;
    io::print("{}", *stream->read_text());
    return 0;
}
```

```text
welcome
```

## Overview

| Name | Use it for |
|---|---|
| [`TcpStream`](#tcpstream) | A connection to another program. Bytes arrive completely and in order |
| [`TcpListener`](#tcplistener) | Waiting for connections |
| [`UdpSocket`](#udpsocket) | Packets, which may get lost |
| [`IpAddress`](#ipaddress), [`SocketAddress`](#socketaddress) | A computer; a computer and a port |
| [`lookup`](#names) | The addresses of a name |

![The calls of a server and of a client](manual/connection.svg)

- Functions that can fail return an `io::Result`, with the error from [`io`](../io/README.md#error).
- Without a timeout, reading can wait forever. Set one for everything that talks to strangers.
- The destructors close the connections.

## `TcpStream`

An `io::Reader` and an `io::Writer`, so everything from [`io`](../io/README.md) works, such as
`write_text`, `print` and `read_text`. Each call goes to the system; use `io::BufferedReader` and
`io::BufferedWriter` for many small pieces.

| Call | Result |
|---|---|
| `TcpStream::connect(host, port)` | By name or address. Tries all addresses of the name |
| `TcpStream::connect(address)` | |
| `TcpStream::connect(host, port, timeout)` | Tries each address at most so long |
| `s.read(buffer)` | 0 when the other side has finished writing |
| `s.write(data)` | Success means only that the system has taken the data |
| `s.finish_writing()` | Tells the other side that no more will come. Reading is still possible |
| `s.set_timeout(duration)` | Reading and writing fail with "timed out" if nothing happens for so long |
| `s.shut_down()` | Ends the connection. Another thread may do this while one waits |
| `s.set_no_delay(true)` | Sends small pieces at once, which is good for questions and answers |
| `s.local_address()`, `s.remote_address()` | |
| `s.handle()` | For functions of `sys` |

```cpp
import core;
import io;
import net;
import text;
import time;

io::Result<text::String> ask(core::Str host, core::Str question) {
    auto stream = net::TcpStream::connect(host, 7000, time::seconds(5));
    if (!stream)
        return stream.error();
    stream->set_timeout(time::seconds(5));
    if (auto r = stream->print("{}\n", question); !r)
        return r.error();
    io::BufferedReader reader(*stream);
    text::String answer;
    if (auto r = reader.read_line(answer, 1000); !r)
        return r.error();
    return answer;
}
```

## `TcpListener`

| Call | Result |
|---|---|
| `TcpListener::bind(address)` | With port 0, the system chooses one |
| `l.accept()` | Waits for the next connection, and returns a `TcpStream`. Several threads may do this |
| `l.local_address()` | With the port that the system has chosen |
| `l.set_timeout(duration)` | `accept` fails with "timed out" if nobody connects for so long |
| `l.shut_down()` | `accept` fails with "canceled" from now on. For another thread |
| `l.handle()` | For functions of `sys` |

`IpAddress::local_v4()` accepts only connections from this computer. `IpAddress::any_v6()` accepts
those from everywhere, on most systems also through IPv4.

## `UdpSocket`

Each packet arrives as a whole or not at all, and in any order.

| Call | Result |
|---|---|
| `UdpSocket::bind(address)` | To send only, use port 0 and `IpAddress::any_v4()` |
| `u.send_to(data, address)` | Sends one packet. Keep it below 1200 bytes |
| `u.receive_from(buffer)` | Waits for one: a `Received` with its `size`, and the address it came `from` |
| `u.set_timeout(duration)`, `u.shut_down()` | As for a `TcpListener`, but for `receive_from` |
| `u.set_broadcast(true)` | Allows to send to all computers of a network |
| `u.local_address()`, `u.handle()` | |

What does not fit into the buffer is lost.

```cpp
auto a = net::UdpSocket::bind({net::IpAddress::local_v4(), 0});
auto b = net::UdpSocket::bind({net::IpAddress::local_v4(), 0});
(void)a->send_to(core::bytes_of("ping"), *b->local_address());
core::u8 buffer[100];
auto packet = b->receive_from(buffer);
io::println("{} bytes, {}", packet->size, packet->from == *a->local_address());
```

```text
4 bytes, true
```

## `IpAddress`

| Call | Result |
|---|---|
| `IpAddress::v4(192, 0, 2, 1)` | With 4 bytes |
| `IpAddress::v6(0x2001, 0xdb8, 0, 0, 0, 0, 0, 1)` | With 8 parts of 16 bits |
| `IpAddress::parse("2001:db8::1")` | A `Result`. For names use `lookup` |
| `IpAddress::local_v4()`, `IpAddress::local_v6()` | This computer, as it sees itself |
| `IpAddress::any_v4()`, `IpAddress::any_v6()` | For listening: all addresses of this computer |
| `a.is_ipv4()`, `a.is_ipv6()` | |
| `a.is_local()`, `a.is_any()` | Whether it is one of those above |
| `a.is_private()` | Whether it is for networks that are not part of the Internet |
| `a.is_multicast()` | Whether it means a group of computers |
| `a.bytes()` | 4 or 16 bytes |

## `SocketAddress`

Has an `ip`, a `port`, and a `scope`, the number of the network interface, which only IPv6 addresses
that start with `fe80` need. `SocketAddress::parse(text)` reads `192.0.2.1:80` or
`[2001:db8::1]:80`.

Both kinds of addresses can be printed with `{}`, and can be keys in a `Map`.

```cpp
auto address = net::SocketAddress::parse("[2001:DB8:0::1]:80");
io::println("{} {}", *address, address->ip.is_private());
```

```text
[2001:db8::1]:80 false
```

## Names

`lookup(host)` finds the addresses of a computer by its name. The result is a `Vec<IpAddress>` with
at least one, and the one to try first comes first. It fails with "host not found" if there is no
such name.

`TcpStream::connect` does this by itself. On Linux, only `/etc/hosts` and the servers in
`/etc/resolv.conf` are asked.

## See also

- [`tls`](../tls/README.md): secure connections
- [`http`](../http/README.md): files from web servers
- [`time`](../time/README.md): `Duration` for timeouts
