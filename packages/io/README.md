# io

Reading and writing: printing, lines from the keyboard, and the interface that files, pipes and
connections share.

```toml
[dependencies]
io = "0.1"
```

```cpp
import io;

int main() {
    io::println("Hello, {}!", "world");
}
```

```text
Hello, world!
```

## Overview

| Name | Use it for |
|---|---|
| [`println`, `print`, `eprintln`](#printing) | Messages |
| [`stdin`, `stdout`, `stderr`](#standard-streams) | The standard streams |
| [`terminal_size`](#the-terminal) | The size of the window |
| [`Reader`](#reader), [`Writer`](#writer) | Where bytes come from and go to |
| [`BufferedReader`](#bufferedreader), [`BufferedWriter`](#bufferedwriter) | Lines, and many small pieces |
| [`MemoryReader`, `StringWriter`](#other-readers-and-writers) | Text in memory as a stream, for example in tests |
| [`Error`](#error) | Why something failed |

## Printing

| Call | Result |
|---|---|
| `print(format, args...)`, `println(format, args...)` | Writes to standard output; `println` also ends the line |
| `println()` | An empty line |
| `eprint(format, args...)`, `eprintln(format, args...)` | The same for standard error |

The formats are those of [`fmt`](../fmt/README.md). Errors are ignored; to notice them, use
`stdout().print` and `stdout().flush`.

Several threads may print at once. Each call writes its text in one piece. To keep several lines
together, hold an `OutputLock`:

```cpp
io::OutputLock lock;
io::println("name: {}", "Ann");
io::println("age:  {}", 31);
```

```text
name: Ann
age:  31
```

## Standard streams

| Call | Result |
|---|---|
| `stdin()` | A `BufferedReader` |
| `stdout()` | A `BufferedWriter`. On a terminal it writes each line at once, otherwise when it is full |
| `stderr()` | A `Writer` without a buffer |

What is left in `stdout()` is written at the end of the program, before a panic, and before
`stdin()` waits for input. This program adds the numbers in its input:

```cpp
import io;
import text;

int main() {
    text::String line;
    int sum = 0;
    for (;;) {
        auto more = io::stdin().read_line(line);
        if (!more) {
            io::eprintln("cannot read: {}", more.error());
            return 1;
        }
        if (!*more)
            break;
        sum += text::parse<int>(line).value_or(0);
    }
    io::println("{}", sum);
    return 0;
}
```

## The terminal

`terminal_size()` returns an `Option` with a `TerminalSize`: how many `columns` and `rows` the
window has. There is nothing if no standard stream is a terminal. A person can change the size at
any time, so ask again before drawing. [`process::Signals`](../process/README.md#signals) can tell
when it changes.

```cpp
int width = 80;
if (auto size = io::terminal_size())
    width = size->columns;
io::println("{}", width > 0);
```

```text
true
```

## `Reader`

A source of bytes. Files, pipes and connections are `Reader`s, so a function that takes an
`io::Reader&` works for all.

| Call | Result |
|---|---|
| `r.read(buffer)` | How many bytes were read. 0 at the end. May be fewer than are still to come |
| `r.read_exact(buffer)` | Fills the whole buffer, or fails with "unexpected end" |
| `r.read_text()` | Everything up to the end, as a `String`. Fails if it is not UTF-8 |
| `r.read_all(bytes)` | Appends everything up to the end to a `Vec<u8>` |

To make one, derive from `Reader` and define `read`.

## `Writer`

A destination for bytes.

| Call | Result |
|---|---|
| `w.print(format, args...)` | Writes formatted text |
| `w.write_text(text)`, `w.write_all(data)` | Writes all of it |
| `w.write(data)` | Writes at least one byte, and returns how many |
| `w.flush()` | Passes on what is still in a buffer |

To make one, derive from `Writer` and define `write`.

```cpp
import core;
import io;
import text;

io::Result<void> write_list(io::Writer& out, core::Span<const int> numbers) {
    for (int n : numbers)
        if (auto r = out.print("{}\n", n); !r)
            return r.error();
    return {};
}

int main() {
    text::String result;
    io::StringWriter writer(result);
    int numbers[] = {1, 2, 3};
    if (write_list(writer, numbers))
        io::println("{}", result.size());
}
```

```text
6
```

## `BufferedReader`

Asks the system for larger pieces, so that reading lines is fast. The source must live longer.

![Buffers sit between the program and the system](manual/buffers.svg)

| Call | Result |
|---|---|
| `BufferedReader(source)` | |
| `b.read_line(line)` | Puts the next line into a `String`, without its end. Returns false if there are no more |
| `b.read_line(line, limit)` | Fails with "too long" if the line has more bytes |
| `b.read(buffer)` | As for every `Reader` |

Always use a limit for what comes from strangers: a line without an end would fill the memory. After
an error such as "timed out", the next call goes on with the same line.

```cpp
io::MemoryReader source("one\ntwo\n");
io::BufferedReader reader(source);
text::String line;
while (reader.read_line(line).value_or(false))
    io::println("[{}]", line);
```

```text
[one]
[two]
```

## `BufferedWriter`

Collects small pieces. The target must live longer. The destructor writes what is left, but cannot
report an error. Call `flush()` before, if it matters.

| Call | Result |
|---|---|
| `BufferedWriter(target)`, `BufferedWriter(target, mode)` | |
| `b.write(data)`, `b.flush()` | As for every `Writer` |
| `b.set_mode(mode)` | |

| `Mode` | Writes |
|---|---|
| `Mode::blocks` | When the buffer is full |
| `Mode::lines` | Also after the end of a line |
| `Mode::direct` | At once |

## Other readers and writers

| Name | |
|---|---|
| `MemoryReader(text)`, `MemoryReader(bytes)` | Reads from memory, which must live longer |
| `StringWriter(string)` | Appends to a `String`. The data must be UTF-8; `flush` fails if the last character is not complete |
| `HandleReader(handle)`, `HandleWriter(handle)` | An open file of [`sys`](../sys/README.md). They do not close it |

All of them have the `read` or `write` of their interface.

## `Error`

Either an error of the system, or a problem with the contents. `Result<T>` is
`core::Result<T, io::Error>`.

| Call | Result |
|---|---|
| `e.is(ErrorKind::not_found)` | Whether it is this error of the system. [`sys`](../sys/README.md#errors) has the list |
| `e.is_unexpected_end()` | The data ended too early |
| `e.is_invalid_text()` | The data should be text, but are not UTF-8 |
| `e.is_too_long()` | A line is longer than the limit |
| `e.is_invalid_data()` | The data break the rules of their format |
| `e.message()` | A few words, such as "file not found". `{}` prints them too |

The functions `Error::unexpected_end()`, `invalid_text()`, `too_long()` and `invalid_data()` make
such errors, for readers of your own.

## See also

- [`fs`](../fs/README.md): files
- [`fmt`](../fmt/README.md): formats
- [`net`](../net/README.md) and [`process`](../process/README.md): connections and pipes
