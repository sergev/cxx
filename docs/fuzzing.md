# Random input

`fuzz/run.py` feeds changed input to everything that reads data from outside, and looks for crashes
and wrong results. It works only on macOS, with an LLVM that has libFuzzer, such as the one of
Homebrew.

```
fuzz/run.py                               # all targets at the same time, for a minute
fuzz/run.py --seconds 600 tls x509        # two of them, for 10 minutes
fuzz/run.py --replay <file> tls           # once, with an input that has failed
```

libFuzzer sees which parts of the program an input reaches, and changes those further that reach
something new. The sanitizers `address` and `undefined` stop the program at each mistake.

| Target | Reads | Also checks |
|---|---|---|
| `json`, `toml` | Texts | What was written is read back as the same |
| `regex` | Patterns and texts | All three ways of searching find the same |
| `zone` | Files and rules of time zones | A moment becomes a local time, and this the same moment |
| `url` | Addresses, and `%20` and so on | The same |
| `http` | Answers of a server, also compressed ones | The size of the file |
| `server` | Requests of clients, several in a row | They mean the same if they arrive in small pieces. No path has `..` |
| `zlib` | Compressed data in all formats | All at once gives the same as in pieces. Compressing and decompressing gives the same |
| `x509` | Chains of certificates, DER and PEM | |
| `crypto` | Signatures, and keys of the other side | |
| `tls` | What a server sends, in both versions | |
| `tls-server` | What a client sends | |
| `archive` | The archives of packages | Nothing is written anywhere else |
| `tool` | `cxx.toml`, `cxx.lock`, the index, and what `clang-scan-deps` prints | What was written is read back as the same |

## How it works

`run.py` copies the sources to `fuzz/build/tree` and changes the copy. It fails if a place that it
wants to change is not there any more.

- Nothing is encrypted, nearly all signatures are good, and random bytes are always the same.
  Otherwise no changed input would get past the first check of TLS. The target `crypto` uses the
  real checks.
- `net` is a network in memory, from `fuzz/net`.
- The programs run in a sandbox, which stops them if they write outside of `fuzz/build` or use the
  network.

The library itself has no switch for any of this.

`fuzz/build/corpus` keeps the inputs that reach something new, for the next time. It begins with
those that `run.py` makes from the tests. `fuzz/build/found` has the inputs that fail, and
`fuzz/build/work` the logs.

## When something is found

1. Write a test for it in the package, and see it fail.
2. Correct the mistake, and run the target again.

Add a target to `fuzz/src/main.cpp` and `run.py` for each new function that reads data from outside.
Then break a check in the copy, to see whether the target would find it.
