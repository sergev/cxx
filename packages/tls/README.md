# tls

Connections that nobody else can read or change: to servers with TLS 1.3 and 1.2, and to clients
with TLS 1.3.

> **The client had one review, and the server none.** There was no complete audit. It is an altered
> version of parts of Mbed TLS. [docs/tls.md](https://github.com/sergev/cxx/blob/main/docs/tls.md)
> tells what is tested.

For web pages use [`http`](../http/README.md), which does all this for both sides.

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
| [`Client`](#client) | A connection to a server |
| [`Options`](#options) | Whom to trust, and what to speak |
| [`Server`](#server) | A connection to a client |
| [`Identity`](#identity) | The certificate and the key of a server |
| [`Connection`](#connection) | What both have in common |
| [`Error`](#error) | Why there is no secure connection |

![A Client sits between the program and a TcpStream](manual/layers.svg)

- **The server must always prove who it is.** Nothing can turn this off. A server for tests can have
  its own certificate, which is added to the roots.
- Ciphers: ChaCha20-Poly1305, AES-128-GCM and AES-256-GCM. Key exchange: X25519MLKEM768, X25519,
  P-256 and P-384.
- With TLS 1.3 and X25519MLKEM768, what is sent today stays secret even if somebody keeps it until
  there are large quantum computers. Many large servers support it.
- **Not supported:** certificates for clients, and continuing an earlier connection. The server does
  not support RSA and TLS 1.2.

## `Connection`

`Client` and `Server` have these functions. Both are an `io::Reader` and an `io::Writer`, so
everything from [`io`](../io/README.md) works, such as `write_text`, `print` and `BufferedReader`.

| Call | Result |
|---|---|
| `c.read(buffer)` | 0 when the other side says that this is the end |
| `c.write(data)` | Sends at least one record. Use a `BufferedWriter` for small pieces |
| `c.flush()` | |
| `c.finish_writing()` | Tells the other side that no more data will come. Reading is still possible |
| `c.problem()` | An `Option` with what was wrong, more precise than the `io::Error` |
| `c.version()`, `c.cipher()`, `c.group()` | What both have agreed on. The group is how they made the key |
| `c.protocol()` | What the server has chosen from the `protocols` of both, or `""` |

If the connection is just cut, reading fails with "unexpected end". Somebody else could have done
it, so do not use what has arrived as if it were complete.

After an error `timed_out`, reading can be tried again. After all others nothing works any more.

`Version` is `tls_1_2` or `tls_1_3`, and `name(version)` is its name, such as "TLS 1.3".

## `Client`

`Client::connect(source, target, host, options)` agrees on a key, and checks that the server is this
`host`. It returns a `Result`.

`source` and `target` are usually the same `TcpStream`. They must live longer, and must not be used
for anything else. Set a timeout for the stream, otherwise a silent server lets the program wait
forever. All this is the same for a `Server`.

## `Options`

| Member | |
|---|---|
| `roots` | The [`x509::Roots`](../x509/README.md#roots) that may say that a server is the right one |
| `protocols` | What will be spoken inside of the connection, such as `"http/1.1"`. The server chooses one |
| `now` | The time for checking certificates. Normally the present |

## `Server`

```cpp
import core;
import io;
import net;
import tls;

int answer_one(net::TcpListener& listener) {
    auto identity = tls::Identity::load("fullchain.pem", "privkey.pem");
    if (!identity) {
        io::eprintln("error: {}", identity.error());
        return 1;
    }
    auto stream = listener.accept();
    if (!stream)
        return 1;
    auto client = tls::Server::accept(*stream, *stream, *identity);
    if (!client) {
        io::eprintln("no secure connection: {}", client.error());
        return 1;
    }
    (void)client->write_text("Hello\n");
    (void)client->finish_writing();
    return 0;
}
```

| Call | Result |
|---|---|
| `Server::accept(source, target, identity, options)` | Agrees on a key, and proves who we are. Returns a `Result` |
| `Server::accept(source, target, identities, options)` | With several: each client gets the first one for the name that it wants, or else the first one that it can use. Panics if there are none |

`ServerOptions` has only the `protocols`, such as `"http/1.1"`. The first one that the client knows
too is used. If a client has sent a list without any of them, there is no connection.

Every connection needs about a millisecond of calculation, and about 50 KB of memory. So let clients
wait in line, and give each only some time: see [`http::Server`](../http/README.md#server).

## `Identity`

| Call | Result |
|---|---|
| `Identity::load(certificates, key)` | From two files in the form PEM |
| `Identity::parse(certificates, key)` | The same from their contents |
| `i.certificate()` | The [`x509::Certificate`](../x509/README.md#certificate) of the server, for example to see when it expires |

- The first certificate is that of the server. Those of the authorities in between follow, as in
  the file `fullchain.pem` of many programs.
- **The key must be for P-256 or P-384**, and have no password. Every authority signs certificates
  for such keys. With OpenSSL: `openssl genpkey -algorithm EC -pkeyopt ec_paramgen_curve:P-256`.
- Fails with an `IdentityError`, which has a `description` and a `message()`. This includes a key
  that does not belong to the certificate. Nobody checks here whether clients will trust it.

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
| `ErrorKind::refused` | The other side does not want this connection |
| `ErrorKind::protocol` | The other side breaks the rules, or somebody has changed the data |

## See also

- [`http`](../http/README.md): files from web servers
- [`net`](../net/README.md): connections without encryption
