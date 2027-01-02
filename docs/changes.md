# Changes of the tool

What is new in each version of `cxx`. The packages of the library have versions of their own.

## Next

- The library files of a workspace member are compiled only once, in the directory `build` of the member,
  and not again for each package that uses it, its tests and its examples. `CXX_SHARED=0` turns this off.
- `cxx.toml` and the other files can use all of TOML 1.1.
- `cxx build --help` describes one command, and `cxx help build` does the same. After a wrong name,
  `cxx` suggests a similar one. `--features=a,b` is the same as `--features a,b`.
- A file with a very long name such as `[a.a.a...]` is an error, and no longer a crash.
- If the archive of a package has a forbidden file whose name is not ASCII, this is an error, and no
  longer a crash.
- TLS refuses an answer about a name that was not sent, and one damaged certificate no longer makes
  the file with the trusted authorities useless.
- Downloads are decrypted and checked much faster, with the instructions of the processor for AES
  and SHA-256.
- The key of a connection is safe from quantum computers too, if the server supports X25519MLKEM768.

## 0.2.0

**Commands**

- `cxx add` and `cxx remove` change the dependencies in `cxx.toml`, and keep its comments.
- `cxx update` asks for the newest compatible versions.
- `cxx tree` shows which packages are used, and `cxx tree <name>` who needs one.
- `cxx check` finds the errors in all files, also in tests and examples, without making a program.
- `cxx clean` removes the results of all builds.
- `cxx install` builds a program from the repository and puts it into `~/.cxx/bin`.
- `--sanitize` lets a program look for its own mistakes with memory, numbers and threads.

**Other changes**

- Each build writes `build/compile_commands.json`, so that editors with `clangd` understand a
  project.
- Two builds in the same directory wait for each other.
- `cxx` says so if a test program was killed by a signal.

Nothing has to be changed in packages. Use `cxx update` to get the library packages 0.1.1, which
`--sanitize address` needs to find mistakes with memory from the heap.

## 0.1.0

The first version: `cxx new`, `build`, `run`, `test` and `publish`.
