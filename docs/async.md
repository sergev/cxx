# Asynchronous I/O

Should the library have I/O that does not wait, and if so, in which form? [Todo.md](../Todo.md)
asks for an answer before task E7, the HTTP server.

> **This is a proposal.** Nothing is decided. The questions are [at the end](#to-decide).

## Proposal

**Build the server with a thread for each connection, and add no asynchronous I/O now.** If a
program needs it later, add a package `async` with coroutines. `io` and `net` stay as they are in
both cases.

The reasons:

- Threads are good enough for the servers that this library is for, up to some thousand
  connections.
- Asynchronous I/O would need a second version of everything that reads or writes: `net`, `tls`,
  `http`, and later each package by others.
- Nothing is lost by waiting. A new package breaks no program, if E7 follows [four
  rules](#rules-for-e7).

## What threads cost

A small server sends back 16 bytes for each 16 that it gets. All clients are connected all the
time, and 8 threads in the same program play their part. Measured on an Apple M1 with 8
processors:

| Connections | A thread for each | One thread for all, with `kqueue` |
|---|---|---|
| 1 | 64,000 requests/s | 53,000 requests/s |
| 100 | 184,000 | 205,000 |
| 1000 | 175,000 | 193,000 |
| 2000 | 167,000 | 189,000 |

- With many connections, waiting for all in one thread is about 10 % faster.
- With 2000 connections and threads, the whole program needed 38 MB of memory, or 19 KB for each.
- Opening a connection takes about 65 µs with a thread, and 50 µs without.
- macOS allows 4096 threads in a program. That is the real limit there.

Read these numbers with care. The clients need most of the time, so they hide a part of the
difference: the single thread does its work with one processor, and the others share several. A
real server also has buffers and TLS for each connection. Linux was not measured.

## The possibilities

| | For | Against |
|---|---|---|
| **A. Only threads** | Exists. Simple code and simple errors. `io::Reader` works for everything | At most some thousand connections, also if most of them are silent |
| **B. A package `async` with coroutines** | Many thousand connections. Code still reads from top to bottom | A second `net`, `tls` and `http`. New mistakes are possible, see below |
| **C. Functions in `io` and `net` that do not wait** | Small, and no new idea | Every user must write a loop and remember where each connection was. TLS and HTTP still need a second version |
| **D. Light threads of our own** | Many connections, and all present code could stay | Needs assembly code for each processor. `thread_local` variables and calls of the C library on macOS can break |

### More about coroutines

The language part is ready: `core` has the types that the compiler needs. Going on with a
coroutine took 2 ns in a test. The work is elsewhere:

- **Two kinds of functions.** One that waits with `co_await` can be called only from another one
  like it. So `io::Reader` cannot be used, nor anything that takes one, such as `tls::Client`.
- **References.** A coroutine can outlive the arguments of its caller. Then a `Str` or a `Span`
  refers to memory that is gone. The library uses them for nearly all arguments, and the compiler
  does not always warn.
- **Ending early.** Stopping a coroutine that waits needs rules of its own.
- **The system.** `sys` needs `kqueue` and `epoll`. Files and the search for host names still
  wait, so they need threads anyway.

I expect this to be larger than E7 itself.

## Rules for E7

These keep the way to B open. They are also good for a server with threads.

1. **The code that understands HTTP does not read.** It gets bytes, and says what they mean or
   that it needs more. The same holds for the new parts of TLS. The present `tls::Client` stays as
   it is.
2. **A handler sees only a request and a response,** and no socket or thread. So the same handler
   could run in another kind of server.
3. **Every connection has limits:** for the time without a request, for the time that one request
   may take, and for its size. Otherwise a few slow clients keep all threads busy.
4. **The number of connections has a limit,** with a default of 1000. Those above it get the
   status 503.

`thread::Pool` does the work, and `process::Signals` with `TcpListener::shut_down` ends the
server. All of them exist.

## When to think again

One of these is enough:

- Somebody has a program that needs more than about 2000 connections at once, most of them silent.
  A chat, or messages to browsers, is typical.
- Threads turn out to be much slower on Linux than here.
- The library gets HTTP/2, where one connection has many requests at the same time.

A server for many clients can also stand behind a proxy such as nginx, which keeps the silent
connections and passes on only the requests.

## To decide

1. Is E7 built with threads only, as proposed?
2. If asynchronous I/O comes later, is it a package `async` with coroutines (B), and not a part of
   `io` and `net` (C)?
3. Is 1000 connections the right default?
