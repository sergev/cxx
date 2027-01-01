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

## Still missing

Everything else on the list was added or decided. These are larger, and are tasks of stage E in
[Todo.md](../Todo.md):

| What | Where it was needed | Package |
|---|---|---|
| Options of the command line, with help text | All three; about 300 lines | new |
| Regular expressions | `search`; about 380 lines | new |
| Going on after Ctrl-C, to end properly | `fetch`, `store` | `sys` |
| The width of the terminal | `fetch`: long names spoil the display | `io` |
| A pool of threads, or a channel between them | `search`, `fetch` each wrote one | `thread`, `sync` |

## Decided

- `String` has `append` and no `+=`, because the same thing has one name everywhere.
- An `Atomic` cannot be moved: another thread could use it at that moment. A list needs
  `Vec<Box<Atomic<T>>>`.
- `cxx new` adds only the packages that its program uses. `cxx add` will make others easy.
- A file need not repeat `using core::Str;` and so on. `using namespace core;` is fine in a file that is
  not a module interface, and in an interface outside of `export`.
- A wrong `{...}` in a format gives several messages, because the compiler explains every step. The text
  in `wrong_format` says what is wrong.
