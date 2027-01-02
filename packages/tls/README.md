# tls

Connections to servers that nobody else can read or change, with TLS 1.3 and TLS 1.2.

> **This package had one review, and no complete audit.** It is an altered version
> of parts of Mbed TLS.
> [docs/tls.md](https://github.com/sergev/cxx/blob/main/docs/tls.md) tells what is tested.

To get files from web servers, use [`http`](../http/README.md), which does all this.

```toml
[dependencies]
tls = "0.1"
```

```cpp
import core;
import io;
import net;
import tls;
import x509;

int fail(core::Str message) {
    io::eprintln("error: {}", message);
    return 1;
}

int show_page() {
    auto roots = x509::Roots::load_system();
    if (!roots)
        return fail(roots.error().message());
    auto stream = net::TcpStream::connect("example.com", 443);
    if (!stream)
        return fail(stream.error().message());
    auto secure = tls::Client::connect(*stream, *stream, "example.com", {.roots = *roots});
    if (!secure)
        return fail(secure.error().message());
    (void)secure->write_text("GET / HTTP/1.0\r\nHost: example.com\r\n\r\n");
    auto page = secure->read_text();
    if (!page)
        return fail(page.error().message());
    io::print("{}", *page);
    return 0;
}
```

## Overview

| Name | What it is |
|---|---|
| [`Client`](#client) | A secure connection |
| [`Options`](#options) | Whom to trust, and what to speak |
| [`Error`](#error) | Why there is no secure connection |

![A Client sits between the program and a TcpStream](manual/layers.svg)

- **The server must always prove who it is.** Nothing can turn this off. A server for tests can have
  its own certificate, which is added to the roots.
- Ciphers: ChaCha20-Poly1305, AES-128-GCM and AES-256-GCM. Key exchange: X25519MLKEM768, X25519,
  P-256 and P-384.
- With TLS 1.3 and X25519MLKEM768, what is sent today stays secret even if somebody keeps it until
  there are large quantum computers. Many large servers support it.
- **Not supported:** servers, certificates for clients, and continuing an earlier connection.

## `Client`

An `io::Reader` and an `io::Writer`, so everything from [`io`](../io/README.md) works, such as
`write_text`, `print` and `BufferedReader`.

| Call | Result |
|---|---|
| `Client::connect(source, target, host, options)` | Agrees on a key, and checks that the server is this `host`. Returns a `Result` |
| `c.read(buffer)` | 0 when the server says that this is the end |
| `c.write(data)` | Sends at least one record. Use a `BufferedWriter` for small pieces |
| `c.flush()` | |
| `c.finish_writing()` | Tells the server that no more data will come. Reading is still possible |
| `c.problem()` | An `Option` with what was wrong, more precise than the `io::Error` |
| `c.version()`, `c.cipher()`, `c.group()` | What both have agreed on. The group is how they made the key |
| `c.protocol()` | What the server has chosen from the `protocols`, or `""` |

`source` and `target` are usually the same `TcpStream`. They must live longer, and must not be used
for anything else. Set a timeout for the stream, otherwise a silent server lets the program wait
forever.

If the connection is just cut, reading fails with "unexpected end". Somebody else could have done
it, so do not use what has arrived as if it were complete.

`Version` is `tls_1_2` or `tls_1_3`, and `name(version)` is its name, such as "TLS 1.3".

## `Options`

| Member | |
|---|---|
| `roots` | The [`x509::Roots`](../x509/README.md#roots) that may say that a server is the right one |
| `protocols` | What will be spoken inside of the connection, such as `"http/1.1"`. The server chooses one |
| `now` | The time for checking certificates. Normally the present |

## `Error`

`Result<T>` is `core::Result<T, tls::Error>`.

| Call | Result |
|---|---|
| `e.kind` | See below |
| `e.message()` | A few words, such as "the certificate has expired" |
| `e.certificate()` | An `Option` with the `x509::Error` |
| `e.to_io()` | The same as an `io::Error` |

| `ErrorKind` | |
|---|---|
| `ErrorKind::connection` | The data could not be sent or received |
| `ErrorKind::connection_lost` | The connection was cut |
| `ErrorKind::certificate` | The server has not proved who it is |
| `ErrorKind::refused` | The server does not want this connection |
| `ErrorKind::protocol` | The server breaks the rules, or somebody has changed the data |

## See also

- [`http`](../http/README.md): files from web servers
- [`net`](../net/README.md): connections without encryption
