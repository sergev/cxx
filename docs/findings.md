# Findings from three programs

Three programs were written with the library from <https://cxxpkgs.github.io>, as a user would do
it, to see what is missing or awkward. This is the list for the review before the first release.
Delete an entry when it is done or decided.

| Program | What it does | Lines |
|---|---|---|
| `search` | A `grep` with its own regular expressions, which searches files in parallel | 810 |
| `fetch` | A downloader for several files at once, with checksums, retries and a display of progress | 551 |
| `store` | A server over TCP that keeps values for other programs, and a file with all changes | 626 |

They have tests, and are not in this repository. `search` finds the same lines as the `grep` of
macOS, but takes about 5 times as long. `store` answered 20000 requests of 20 clients in 0.4
seconds.

What worked well: the packages fit together, errors as values are easy to pass on, and most mistakes
were found by the compiler. `fs::TemporaryFile`, `fs::replace_text`, `thread::spawn` and
`io::Writer` did just what was needed.

## Change before the release

These change existing names or behavior, or are about safety.

- **`io::BufferedReader::read_line` has no limit.** A client that never sends the end of a line
  fills the memory of a server. It needs a limit, or a second function with one.
- **`read_line` loses data after an error.** If the connection is slow and `read` fails with "timed
  out", the part of the line that had arrived is gone. So a timeout cannot be used to look at
  something else for a moment. The part should stay in the buffer.
- **Nobody can interrupt `accept` or `read`.** `store` connects to itself to end `accept`, and looks
  every 200 ms whether it should stop. `TcpStream` and `TcpListener` need a function that another
  thread can call.
- **`http::Client::get` says too little and too late.** The size and the type of the file are not
  available, so there is no percentage, and the status is known only after the body was written to
  the output. `Response` should contain the headers, and there should be a way to see them before
  the body. Requests need headers of their own, for example to continue a download. This changes the
  interface more than anything else here.
- **`return r.error();` does not compile if the error is a `String`,** or another type that cannot
  be copied. It must be `return core::move(r.error());`. This happened in `search` and `fetch`. A
  `Result` that is not used any more could give its error away, or a small function such as
  `pass_on(r)` could do it.

## Missing in the library

| What | Where it was needed | Package |
|---|---|---|
| Options of the command line, with help text | All three; about 300 lines | new |
| Regular expressions | `search`; about 380 lines | new |
| Small and large letters: `to_lower`, comparing without them | `search`, `fetch` | `text` |
| Repeating a text or a character, and a width that is known only when the program runs | `search` | `text`, `fmt` |
| Bytes as hexadecimal digits, and back | `fetch`, `store`; also in the tool and in examples | `text` or `fmt` |
| Sizes such as "1.5 MB" | `fetch` | `fmt` |
| Decoding `%20` in an address | `fetch`, `store` | `http` |
| A view of bytes as text, if they are UTF-8 | `search` uses `reinterpret_cast` | `text` |
| Reading everything from a `Reader` as bytes; there is only `read_text` | `search` | `io` |
| Cutting a file to a size | `store` writes it again instead | `fs` |
| Going on after Ctrl-C, to end properly | `fetch`, `store` | `sys` |
| The width of the terminal | `fetch`: long names spoil the display | `io` |
| A pool of threads, or a channel between them | `search`, `fetch` each wrote one | `thread`, `sync` |

## Awkward

- `is_ready ? "a" : "bcd"` cannot be used as a `Str`, because the two literals have different types.
  One must be `Str("a")`. The message of the compiler does not say so.
- `Option(x)` and `Option<T>(x)` are not the same: the first does not compile.
- `Vec` has `slice`, but no `slice_from`, which `Str` and `Span` have.
- `String` has no `+=`; it is called `append`. Maybe that is right, but everybody will try it.
- `Vec`, `Span`, `Timestamp` and `Option` cannot be formatted with `{}`. At least for tests and for
  finding mistakes that would help.
- An `Atomic` cannot be moved, so there is no `Vec<Atomic<T>>`. `fetch` has a `Box` for each one.
- Each partition needs its own list of `using core::Str;` and so on. Together the three programs
  have 24 such lines.

## The tool

- **One wrong line gives more than 5 KB of output.** Ninja prints the whole command of the compiler
  before the message. `cxx` should show only the message, and the command only with an option.
- **Paths of packages are long in messages:**
  `../../../../../../private/tmp/.../core/0.1.0-4497f4ce/src/option.cppm`. The short form
  `core-0.1.0/src/option.cppm`, which panics have, would be better, but editors cannot open it.
- A wrong `{...}` in a format gives four messages, and the useful one, the text in `wrong_format`,
  is in the middle.
- Every program needs the packages `core`, `text` and `collections` in its manifest. `cxx new` could
  add them.
