# http

Getting files from web servers, sending requests to them, and answering requests, with HTTP/1.1.
Both sides can use TLS.

```toml
[dependencies]
http = "0.1"
```

```cpp
import http;
import io;
import text;

int show_page() {
    http::Client client;
    text::String page;
    io::StringWriter writer(page);
    auto response = client.get("https://example.com/", writer);
    if (!response) {
        io::eprintln("error: {}", response.error());
        return 1;
    }
    if (response->status != 200) {
        io::eprintln("the server answered with status {}", response->status);
        return 1;
    }
    io::print("{}", page);
    return 0;
}
```

## Overview

| Name | What it is |
|---|---|
| [`Client`](#client) | Gets files, sends requests, and keeps its connection for the next one |
| [`Options`](#options) | Limits for size and time, and compression |
| [`Request`](#request) | An address with headers, a method and a body |
| [`Response`](#response) | What the server says |
| [`Url`](#url) | An address in its parts |
| [`Server`](#server) | Answers requests |
| [`Error`](#error) | Why there is no answer |

- Certificates are checked, and nothing can turn this off.
- Redirections are followed, but never from `https://` to `http://`.
- **Not supported:** cookies, HTTP/2, and in the client requests that are too large for the memory.

## `Client`

| Call | Result |
|---|---|
| `Client()`, `Client(options)` | |
| `c.get(url, output)` | Writes the file to an `io::Writer`, and returns a `Result` with the `Response` |
| `c.send(request, output)` | The same with headers, any method, and a body |
| `c.send(request, output, accept)` | First shows the response to the function. If that returns false, nothing is written |
| `c.get(request, output)`, `c.get(request, output, accept)` | The same as `send`. Panic if the method is not `GET`, or if there is a body |

**Every status is a success here**, also 404. Then the output gets what the server says about it.
After an error, the output can have a part of the file. At the end, the output is flushed.

Use one `Client` for several files from the same server, and another one for each thread. This
writes a file only if the server has it:

```cpp
import core;
import fs;
import http;
import io;

bool download(http::Client& client, core::Str url, core::Str path) {
    auto file = fs::TemporaryFile::create_in(fs::parent(path).value_or("."));
    if (!file)
        return false;
    http::Request request{.url = url};
    auto response = client.get(request, file->file(),
                               [](const http::Response& r) { return r.status == 200; });
    if (!response || response->status != 200)
        return false;
    return bool(file->keep_as(path));
}
```

### Sending

```cpp
import core;
import http;
import io;
import text;

bool add_note(http::Client& client, core::Str note) {
    const http::Request::Header headers[] = {{"Content-Type", "text/plain; charset=utf-8"}};
    text::String answer;
    io::StringWriter writer(answer);
    auto response = client.send({.url = "https://example.com/notes",
                                 .headers = headers,
                                 .method = "POST",
                                 .body = core::bytes_of(note)}, writer);
    return response && response->status == 201;
}
```

- **After a redirection** with status 303, and for `POST` also with 301 and 302, the client asks the
  next address with `GET` and without the body. Otherwise it sends the same again.
- **If the connection is lost**, the server may have done what it was asked for, or not. The client
  tries again by itself only if the connection was an old one, and the method is `GET`, `HEAD`,
  `PUT`, `DELETE`, `OPTIONS` or `TRACE`, where twice is the same as once.
- The answer to `HEAD` has no file. `expected_size` tells how large it would be.

### Proxies

The environment can name a proxy, as for `curl`: `https_proxy` and `http_proxy`, or `all_proxy` for
both, with a value such as `http://user:password@proxy.example:3128`. `no_proxy` is a list of hosts
that need none, separated by commas.

## `Options`

| Member | Default | |
|---|---|---|
| `roots` | Those of the system | The [`x509::Roots`](../x509/README.md#roots) to trust. Several clients can share them |
| `size_limit` | No limit | The largest file that is accepted |
| `redirection_limit` | 5 | |
| `connect_timeout` | 10 s | For reaching the server, until the request can be sent |
| `progress_timeout`, `progress_bytes` | 30 s, 30 KiB | Gives up if fewer bytes arrive in this time |
| `user_agent` | `cxx-http/0.1` | |
| `stop` | none | An `Atomic<bool>`. When another thread sets it to true, requests fail with `canceled` |
| `compression` | `false` | Asks servers to compress files with gzip, and decompresses them |

```cpp
http::Client client({.size_limit = 10'000'000, .connect_timeout = time::seconds(3)});
```

With `compression`:

- `size_limit` is for the decompressed file. Set one, because a small answer can become a very large
  file.
- `expected_size` is not known if the file was compressed.
- A request with its own `Accept-Encoding` or `Range` gets the file as the server sends it.

## `Request`

| Member | Default | |
|---|---|---|
| `url` | | |
| `headers` | None | A list of `Header`, each with a `name` and a `value` |
| `method` | `"GET"` | Any, in capital letters, except `CONNECT` |
| `body` | Empty | The bytes to send. `core::bytes_of(text)` makes them from text |


```cpp
const http::Request::Header headers[] = {{"Range", "bytes=1000-"}};
http::Request request{.url = "https://example.com/file", .headers = headers};
```

The headers replace the usual `User-Agent` and `Accept`. Those that belong to the connection, such
as `Host` and `Content-Length`, are an error. `Authorization` and `Cookie` are not
sent to another server after a redirection.

## `Response`

| Member | |
|---|---|
| `r.status` | 200 if everything is good, 404 if there is no such file |
| `r.url` | Where it was found, after all redirections |
| `r.size` | How many bytes were written |
| `r.expected_size` | An `Option` with the size of the file, if the server says it before |
| `r.header(name)` | An `Option` with the value of a header. Small and large letters are the same |
| `r.headers` | All of them as they were sent, as a `Vec` of `Header` with a `name` and a `value` |

## `Server`

```cpp
import core;
import http;
import io;
import net;
import text;

void answer(http::ServerRequest& request, http::ServerResponse& response) {
    if (request.path != "/hello")
        return (void)response.send_error(404);
    text::String name = request.parameter("name").value_or(text::String("world"));
    (void)response.send_text(text::concat("Hello, ", name));
}

int serve() {
    auto listener = net::TcpListener::bind({net::IpAddress::local_v4(), 8080});
    if (!listener)
        return 1;
    http::Server server(*core::move(listener));
    server.run(answer);
    return 0;
}
```

| Call | Result |
|---|---|
| `Server(listener)`, `Server(listener, options)` | Panics if a limit is 0 |
| `s.use_tls(identity)`, `s.use_tls(identities)` | From now on, clients must use `https://`. Panics if there are none |
| `s.run(handler)` | Calls the function for each request, until `shut_down` |
| `s.shut_down()` | Ends `run` after the requests that have begun. Any thread may call this, also a handler |
| `s.address()` | Where it listens |
| `s.connection_count()` | How many clients are connected |
| `serve(input, output, handler, options)` | Answers the requests from any `io::Reader`. Good for tests, without a network |

- **The handler is called in several threads at the same time.** Data that it changes need a
  [`sync::Mutex`](../sync/README.md). A `Handler` is any function or lambda with these parameters.
- **Without `use_tls` there is no encryption.**
- The server refuses everything in a request that is not clear, and closes the connection then.
- A panic in a handler ends the whole program, as everywhere.

For `https://`, give the server its certificate and key. They must be for P-256 or P-384; see
[`tls::Identity`](../tls/README.md#identity). Clients need TLS 1.3, which all browsers since 2020
have.

```cpp
import core;
import http;
import io;
import tls;

bool use_certificates(http::Server& server) {
    auto identity = tls::Identity::load("fullchain.pem", "privkey.pem");
    if (!identity) {
        io::eprintln("{}", identity.error());
        return false;
    }
    server.use_tls(*core::move(identity));
    return true;
}
```

Certificates expire after some weeks or months. Call `use_tls` again with the new ones, also while
the server runs; then new connections use them. With several identities, each client gets the one
for the name that it wants.

To end it with Ctrl-C, call `shut_down` after [`process::Signals`](../process/README.md#signals) has
got a signal. [`examples/site`](https://github.com/sergev/cxx/tree/main/examples/site) does this.

### `ServerRequest`

| Member | |
|---|---|
| `r.method` | Such as `GET`. Answer `HEAD` like `GET`; the server leaves out the body |
| `r.path` | Starts with `/`, without `%20` and so on, and without what follows a `?` |
| `r.parameter(name)` | An `Option` with the value of `name` in `/search?name=value` |
| `r.header(name)` | An `Option` with the value of a header. Small and large letters are the same |
| `r.headers` | All of them, as a `Vec` of `Header` with a `name` and a `value` |
| `r.body` | An `io::Reader` for what the client sends, such as `r.body.read_text()` |
| `r.body_size` | An `Option` with its size, if it is known before |
| `r.target` | The address as it was sent |
| `r.host` | The name by which the client knows the server |
| `r.is_secure` | Whether the connection is encrypted |
| `r.remote` | The address of the client, or of a proxy in between |

A path never has the parts `.` and `..`, or control characters. So it is safe to append it to the
name of a directory, except that symbolic links can lead to other places.

### `ServerResponse`

| Call | Result |
|---|---|
| `r.status` | 200 at first. From 200 to 599 |
| `r.set_header(name, value)` | Replaces a header, or adds one |
| `r.add_header(name, value)` | Keeps others with the same name, as `Set-Cookie` needs |
| `r.send(type, body)` | Sends text or bytes with a type such as `application/json` |
| `r.send_text(text)` | The same with `text/plain` |
| `r.send_error(status)` | Sends a status with a few words, such as `404 Not Found` |
| `r.redirect(location)`, `r.redirect(location, status)` | To another address. The status is 303, if there is none |
| `r.start(type)`, `r.start(type, size)` | Returns an `io::Writer`, for a body that is large or not ready yet |
| `r.cancel()` | After `start`: breaks the connection, so that the client sees that something is missing |
| `r.is_started()` | Whether something was sent |

- Each request gets one answer. A second one panics, and so do headers after it. Without any, the
  client gets the status and the headers.
- Headers that belong to the connection, such as `Content-Length`, panic too. Control characters in
  a value become spaces, so that text from a client cannot add a header.
- Sending fails if the client has gone or is too slow. Most handlers can ignore this.
- After `start` with a size, write exactly so much.

| Call | Result |
|---|---|
| `status_text(status)` | Such as `Not Found` |
| `date_text(moment)` | The form for headers such as `Last-Modified` |

### `ServerOptions`

| Member | Default | |
|---|---|---|
| `connection_limit` | 1000 | Each connection has a thread. Clients above this get the status 503 |
| `body_limit` | 1 MiB | The largest body. Otherwise the client gets the status 413, or reading fails with "too long" |
| `head_limit` | 32 KiB | For the address and the headers |
| `idle_timeout` | 60 s | How long a connection may be silent between two requests |
| `head_timeout` | 20 s | For sending the headers |
| `progress_timeout`, `progress_bytes` | 30 s, 30 KiB | Gives up if fewer bytes are sent or received in this time. The work of the handler does not count |
| `shut_down_timeout` | 10 s | How long `run` waits for unfinished requests after `shut_down` |

## `Url`

| Call | Result |
|---|---|
| `Url::parse(text)` | A `Result`. A user name is an error, and a part after `#` is left out |
| `u.resolve(reference)` | Another address, as it stands in a file with this one, such as `../c` |
| `u.to_string()` | |
| `u.authority()` | The host, with the port if it is not the usual one |
| `u.clone()` | A copy |
| `u.is_secure`, `u.host`, `u.port`, `u.path` | Its parts. The path contains the part from the `?` |

| Call | Result |
|---|---|
| `percent_encode(text)` | For a part of a path, or a value after the `?` |
| `percent_decode(text)` | The opposite, as an `Option`. The result can contain everything, also `/` |

```cpp
auto url = http::Url::parse("https://example.com/a/b.html");
io::println("{}", url->resolve("../search?q=")->to_string());
io::println("{}", http::percent_encode("C++ & more"));
```

```text
https://example.com/search?q=
C%2B%2B%20%26%20more
```

## `Error`

Has a `kind`, a `description`, a `message()` and `clone()`. `Result<T>` is
`core::Result<T, http::Error>`.

| `ErrorKind` | |
|---|---|
| `invalid_url`, `invalid_header`, `invalid_method` | The request is wrong, or not supported |
| `canceled` | By `stop` |
| `no_connection`, `connection_lost`, `timed_out` | The server cannot be reached, or is gone, or too slow |
| `certificate` | The server has not proved who it is |
| `insecure` | No secure connection is possible for another reason |
| `protocol` | The answer is not valid |
| `redirection` | Too many, or one that is not allowed |
| `proxy` | The proxy refuses to help |
| `too_large` | The file is larger than the limit |
| `output` | The data could not be written |

## See also

- [`tls`](../tls/README.md): other protocols with TLS
- [`json`](../json/README.md): reading the answers of many servers
