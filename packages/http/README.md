# http

Getting files from web servers, and sending requests to them, with HTTP/1.1, and with or
without TLS.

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
| [`Error`](#error) | Why there is no answer |

- Certificates are checked, and nothing can turn this off.
- Redirections are followed, but never from `https://` to `http://`.
- **Not supported:** cookies, HTTP/2, and requests that are too large for the memory.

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
