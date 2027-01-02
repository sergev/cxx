# sys

The only package that talks to the operating system. It is low-level on purpose: nothing is
buffered, nothing uses the heap, and nothing is released by itself.

**Most programs need the packages above it instead:**

| Instead of | Use |
|---|---|
| Files and streams | [`fs`](../fs/README.md), [`io`](../io/README.md) |
| Arguments and variables | [`env`](../env/README.md) |
| Programs, pipes and signals | [`process`](../process/README.md) |
| Threads and locks | [`thread`](../thread/README.md), [`sync`](../sync/README.md) |
| Sockets | [`net`](../net/README.md) |
| Clocks, random bytes | [`time`](../time/README.md), [`random`](../random/README.md) |

```toml
[dependencies]
sys = "0.1"
```

```cpp
import core;
import sys;

int main() {
    auto written = sys::write(sys::standard_output, core::bytes_of("Hello\n"));
    return written ? 0 : 1;
}
```

```text
Hello
```

## Overview

| Group | Contents |
|---|---|
| [Errors](#errors) | `Error`, `ErrorKind`, `Result` |
| [Files](#files) | `open`, `read`, `write`, `metadata`, `rename` |
| [Directories](#directories) | `open_directory`, `make_directory` |
| [Programs](#programs) | `start_program`, `wait_for`, `make_pipe`, `poll` |
| [Signals](#signals) | `catch_signal`, `release_signal` |
| [Sockets](#sockets) | `open_socket`, `connect`, `accept`, `lookup_host` |
| [Threads](#threads) | `start_thread`, `wait_on`, `Lock` |
| [Memory, clocks and the program](#memory-clocks-and-the-program) | `map_memory`, `steady_clock`, `exit` |

- The interface is the same on every system, and mentions none of their types.
- Times are nanoseconds in an `i64`. A negative timeout means forever.
- Paths are UTF-8, have at most 4095 bytes, and contain no zero byte.
- Programs started by this one inherit only the files that are named for them.

## Errors

Functions that can fail return a `Result<T>`, which is `core::Result<T, sys::Error>`.

| Member of `Error` | |
|---|---|
| `e.kind`, `e.is(kind)` | What happened, as an `ErrorKind` |
| `e.message()` | A few words, such as "file not found" |
| `e.code()` | The number that the system uses, or 0. It means something else on another system |

| `ErrorKind` | |
|---|---|
| Files | `not_found`, `already_exists`, `permission_denied`, `is_directory`, `not_directory`, `directory_not_empty`, `no_space`, `read_only`, `too_many_files`, `too_many_links` |
| Connections | `address_in_use`, `address_not_available`, `connection_refused`, `connection_reset`, `host_not_found`, `not_connected`, `unreachable` |
| Everything | `broken_pipe`, `canceled`, `interrupted`, `invalid_input`, `out_of_memory`, `timed_out`, `unsupported`, `would_block`, `other` |

## Files

A `Handle` is an open file. It is only a `number`: it has no destructor, and copies mean the same
file. `standard_input`, `standard_output` and `standard_error` are always open.

| Call | Result |
|---|---|
| `open(path, mode)` | A `Handle` |
| `close(file)` | |
| `read(file, buffer)` | How many bytes were read. 0 at the end. May be less than the file has |
| `write(file, data)` | How many bytes were written, at least one |
| `seek(file, offset, from)` | Moves the place for both. Returns the distance from the start |
| `is_terminal(file)` | Whether a person sits in front of it |
| `terminal_size(file)` | An `Option` with its `TerminalSize`: the `columns` and `rows` |
| `set_size(file, size)` | Cuts the file, or adds zeros |
| `sync(file)` | Waits until the contents are on the disk |
| `lock(file)` | Keeps other programs away that call this too, until the file is closed |
| `try_lock(file)` | The same without waiting: false if another one has the lock |

| `OpenMode` | |
|---|---|
| `read` | The file must exist |
| `write` | Creates the file, or removes its old contents |
| `append` | Creates the file if necessary, and always writes at the end |
| `create_new` | The file must not exist |
| `update` | For reading and writing. The file must exist |

`SeekFrom` is `start`, `current` or `end`.

| Call | Result |
|---|---|
| `metadata(file)`, `metadata(path)` | The `Metadata`. Follows symbolic links |
| `link_metadata(path)` | That of the link itself |
| `set_executable(path, executable)` | Allows or forbids to run the file |
| `remove_file(path)` | |
| `rename(from, to)` | Replaces `to` if it exists. Both must be on the same file system |
| `make_link(target, path)` | Creates a symbolic link |
| `read_link(path, buffer)` | Its target, in the buffer |

`Metadata` has a `kind`, `is_executable`, the `size` in bytes, and `modified` in nanoseconds since
1970. `FileKind` is `file`, `directory`, `link` or `other`.

## Directories

| Call | Result |
|---|---|
| `make_directory(path)`, `remove_directory(path)` | The directory to remove must be empty |
| `current_directory(buffer)` | Where relative paths start |
| `open_directory(path)` | A `Directory`, which holds a `state` of the system |
| `read_directory(directory)` | The next `DirectoryEntry`, or nothing after the last one |
| `close_directory(directory)` | |

A `DirectoryEntry` has a `kind`, and a `name` that is valid until the next call. The order is not
defined. 4096 bytes are enough for every path.

## Programs

| Call | Result |
|---|---|
| `start_program(request)` | A `Process`, which is only a `number` |
| `replace_program(request)` | Runs it in place of this one. Returns only an error |
| `wait_for(process)` | Waits for the end, and returns the `ExitStatus`. Only once for each program |
| `try_wait_for(process)` | The same without waiting: nothing if it is still running |
| `stop(process, how)` | `StopRequest::ask` lets it save its work, `StopRequest::force` ends it at once |
| `process_id()` | The number of this program |

A `ProgramRequest` has these members. All texts end with a zero byte, and the lists with a null
pointer.

| Member of `ProgramRequest` | |
|---|---|
| `program` | A path |
| `arguments` | The first one is the name of the program |
| `environment` | As `"NAME=value"`, or null for that of this program |
| `directory` | The current directory of the new program, or null |
| `input`, `output`, `error` | Its standard streams |

An `ExitStatus` has the `code` of the program, and the `signal` that killed it, or 0.

| Call | Result |
|---|---|
| `make_pipe()` | A `Pipe` with a `read_end` and a `write_end` |
| `write_to_pipe(pipe, data)` | As `write`, but never kills the program if nobody reads |
| `set_nonblocking(file, nonblocking)` | Operations fail with `would_block` and do not wait |
| `poll(items, timeout)` | Waits until one of several files is ready. Returns whether one is |

A `PollItem` has a `file`, says with `want_read` and `want_write` what to wait for, and gets the
answers in `can_read` and `can_write`.

## Signals

| Call | Result |
|---|---|
| `catch_signal(signal)` | It no longer ends the program. An `Option` with a file to wait for |
| `release_signal(signal)` | It does again what it did at the start |
| `signal_number(signal)` | The number that the system uses, as in an `ExitStatus` |

| `Signal` | When it comes |
|---|---|
| `interrupt` | Ctrl-C |
| `terminate` | Another program asks this one to end, or the computer is shut down |
| `hang_up` | The window of the terminal was closed |
| `resize` | The window of the terminal has another size now |

The file can be read whenever the signal came. Wait for it with `poll`, and read all its bytes,
which mean nothing. Do not close it.

`catch_signal` returns nothing if whoever started the program wants the signal to be ignored, as
`nohup` does. It panics if the signal is caught already.

## Sockets

They are `Handle`s too: `close`, `poll` and `set_nonblocking` work for them.

| Call | Result |
|---|---|
| `open_socket(kind, is_ipv6)` | `SocketKind::stream` is TCP, `SocketKind::datagram` is UDP |
| `connect(socket, address, timeout)` | |
| `bind(socket, address)`, `listen(socket, backlog)` | |
| `accept(socket)` | Waits for a connection: an `Accepted` with its `socket` and the `remote` address |
| `send(socket, data)`, `receive(socket, buffer)` | How many bytes. 0 if the other side will not send more |
| `send_to(socket, data, address)` | One datagram |
| `receive_from(socket, buffer)` | A `Received` with the `size`, and the address it came `from` |
| `shut_down(socket, reading, writing)` | Ends one direction or both. The socket must still be closed |
| `local_address(socket)`, `remote_address(socket)` | |
| `set_option(socket, option, value)` | |
| `parse_address(text)` | An `Option` with the address, such as `127.0.0.1` or `::1` |
| `lookup_host(name, results)` | Finds the addresses of a name. Returns how many there are |

A `SocketAddress` has an `ip` of 16 bytes, `is_ipv6`, a `port`, and a `scope` for some IPv6
addresses. For IPv4, only the first 4 bytes count.

| `SocketOption` | |
|---|---|
| `reuse_address` | Use a port that was in use until a moment ago |
| `broadcast` | Send to all computers of a network |
| `no_delay` | Send small pieces at once |
| `only_ipv6` | Do not accept IPv4 through an IPv6 socket |

On Linux, `lookup_host` reads `/etc/hosts` and asks the servers in `/etc/resolv.conf`. Other ways to
find names, which the C library supports, do not work.

## Threads

| Call | Result |
|---|---|
| `start_thread(function, argument, stack_size)` | A `Thread`, which holds a `state` |
| `join_thread(thread)` | Waits for its end. Must be called exactly once |
| `thread_id()` | The number of the current thread, never 0 |
| `processor_count()` | How many threads can run at the same time |
| `yield_thread()` | Lets another thread run |
| `wait_on(value, expected, timeout)` | Waits while the value is the expected one. False if the time has passed |
| `wake_one(value)`, `wake_all(value)` | Ends this waiting in one thread, or in all |

`wait_on` may also return without a reason, so check the value again.

A `Lock` lets only one thread at a time continue, with `lock()`, `try_lock()` and `unlock()`. It can
be a global variable. `Locked` keeps it until the end of a block:

```cpp
static sys::Lock lock;
static int count = 0;
{
    sys::Locked locked(lock);
    count++;
}
```

## Memory, clocks and the program

| Call | Result |
|---|---|
| `map_memory(size)` | Whole pages, filled with zeros |
| `unmap_memory(start, size)` | Returns them, or a part |
| `page_size()` | |
| `random_bytes(buffer)` | Fills the buffer with bytes that nobody can predict |
| `wall_clock()` | The time since 1970 in UTC. Jumps when the clock is set |
| `steady_clock()` | The time since some moment. Never goes back |
| `sleep(nanoseconds)` | |
| `argument_count()`, `argument(index)` | The first argument is the name of the program |
| `environment_entry(index)` | `"NAME=value"`, or nothing after the last one |
| `exit(status)` | Ends the program after the destructors of global variables |
| `abort()` | Ends it at once, as a crash |
| `report_panic(message, at)` | The panic handler of every program that contains `sys` |
| `system`, `processor` | What the program was compiled for |

`System` is `macos` or `linux`, and `Processor` is `arm64` or `x86_64`. Both can be used in
`if constexpr`.

```cpp
auto start = sys::steady_clock();
sys::sleep(2'000'000);
if (sys::steady_clock() - start >= 2'000'000 && sys::argument_count() == 1)
    io::println("at least 2 ms");
```

```text
at least 2 ms
```

## See also

- [`core`](../core/README.md): `Result`, `Span` and panics
