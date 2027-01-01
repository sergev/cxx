# Todo

Work plan for the design in [README.md](README.md). Do the tasks in order: each one
relies only on those before it. A stage is finished when its **Done when** check passes
on both macOS and Linux.

Stages 1 to 6 match the README roadmap; stage 0 is added to test the riskiest
assumptions first. These are not the *bootstrap* stages 0, 1 and 2 of the
`cxx` tool, which are always called "bootstrap stage N" here.

## Differences from the README roadmap

- **`cxx test` moves from stage 3 to stage 2.** The library needs tests from its first
  package.
- **Packages needed for self-hosting come first in stage 4**, so stage 5 does not wait
  for `net`, `math` and the rest.

## Decisions to make

Each has a suggested answer. The stage shows when it is needed.

| Stage | Question | Suggestion |
|---|---|---|
| 0 | Oldest supported Clang | The release used in stage 0; raise it deliberately |
| 0 | First CPU architectures | arm64 on macOS; arm64 and x86-64 on Linux |
| 1 | What does `cxx new` print with before `io` is available? | Declare `puts` as `extern "C"`; switch to `io` in task 3.12 |
| 2 | Where do library sources live during development? | In `repo/packages/<name>/0.1.0/`, editable until first published |
| 3 | How is a package added to the local repository? | A `cxx publish` command; the README has none yet |
| 3 | How are programs in `examples/` built? | `cxx run --example <name>`; the README has no command yet |
| 5 | Where do TOML, JSON and SHA-256 code live after the port? | As ordinary packages outside the standard set |
| 6 | How does the self-hosted tool use HTTPS without a TLS package? | Run the system's `curl` and `tar`; replace them later |

## Stage 0: Prove the toolchain

Small throwaway experiments. Record the results in `docs/toolchain.md`.

- [ ] **0.1** Choose the minimum Clang version. Write down how to install LLVM and Ninja
      on macOS and Linux. Apple's Clang does not include `clang-scan-deps`.
      Check that the chosen version supports the C++23 features we rely on: deducing
      `this`, `if consteval`, and longer-lived temporaries in range-`for`.
- [ ] **0.2** Build a two-module program by hand with the README's base flags. Record
      the exact commands for compiling an interface, a partition and an object file.
- [ ] **0.3** Run `clang-scan-deps -format=p1689` on it and save the output as a sample
      for the parser tests.
- [ ] **0.4** Define `std::initializer_list`, the comparison types and the coroutine
      types in a module as `extern "C++"`. Check that braced lists, `<=>` and a
      coroutine compile in a file that imports it.
- [ ] **0.5** Find out how to get placement `new`, and source locations for panics,
      without adding to `std`. Try `__builtin_FILE()` and `__builtin_LINE()` as default
      arguments.
- [ ] **0.6** On macOS, link with `-nostdlib++` and print using only declarations written
      by hand, with no system headers.
- [ ] **0.7** On Linux, do the same with no libc: own `_start`, raw system calls, static
      link. Run global constructors from `.init_array`, which `test` depends on.
- [ ] **0.8** List the symbols the compiler still expects: `memcpy`, `memmove`, `memset`,
      `memcmp`, `__cxa_atexit`, `__cxa_pure_virtual`, static-variable guards, 128-bit
      division. Decide which to supply and which to turn off with flags.
- [ ] **0.9** Update the base flags and the `std` exception in the README if the
      experiments require it.

**Done when** a program made of two modules, without any standard library, prints a line
on macOS and Linux.

## Stage 1: Bootstrap tool

`cxx new`, `cxx build` and `cxx run`, with `path` dependencies only. Written in C++23
using the system's C++ library, in `tool/`.

### Foundation

- [ ] **1.1** Create `tool/` and a bootstrap script that compiles it with one command.
- [ ] **1.2** Keep files, processes and the environment behind a small internal layer.
      This is the part that stage 5 replaces.
- [ ] **1.3** Add a unit test program and a script for end-to-end tests that run `cxx` in
      temporary directories.
- [ ] **1.4** Set up continuous integration on macOS and Linux.
- [ ] **1.5** Define how errors are reported: one format, with file and line where known,
      and fixed exit codes.
- [ ] **1.6** Add command-line parsing, `--help` and `--version`.

### Reading a package

- [ ] **1.7** Write a TOML parser for the subset the manifest uses. Errors give the line.
- [ ] **1.8** Write `docs/manifest.md`, then load and validate `cxx.toml`: names, version
      syntax, unknown keys. Reject a package called `std`.
- [ ] **1.9** Find the source files: `src/lib.cppm`, `src/main.cpp`, partitions.
- [ ] **1.10** Load `path` dependencies recursively. Report cycles, and two different
      packages with the same name.

### Building

- [ ] **1.11** Locate Clang, `clang-scan-deps` and Ninja. Check versions and explain what
      to install if something is missing.
- [ ] **1.12** Write a JSON parser, run the scanner and read its output.
- [ ] **1.13** Check module names against the package name, and imports against the
      manifest. Report a missing dependency by name.
- [ ] **1.14** Sort files by dependency and report import cycles.
- [ ] **1.15** Generate `build.ninja` for debug and release, including linking.
- [ ] **1.16** Implement `cxx build [--release]`. Scan again only when sources or manifests
      change.
- [ ] **1.17** Store compiled modules under a hash of source, flags, compiler version and
      dependencies. Needs SHA-256.

### Commands

- [ ] **1.18** Implement `cxx run`, passing on arguments and the exit status.
- [ ] **1.19** Implement `cxx new` and `--lib`. Refuse an existing directory. Until `test`
      exists, leave the test file out of the `--lib` template.
- [ ] **1.20** Test end to end: new project, library with partitions, chain of `path`
      dependencies, rebuild after an edit, no work when nothing changed, and each error
      message.

**Done when** `cxx new hello && cd hello && cxx run` prints a greeting, and a program
using two `path` libraries rebuilds only what an edit affects.

## Stage 2: First library milestone

Packages `core`, `sys`, `alloc`, `text`, `fmt`, `io` and `test`, in
`repo/packages/`, connected by `path` dependencies for now.

`test` is the last package in the dependency chain, so the lower packages first use a
minimal check program and get proper tests in task 2.21.

### `core`

- [ ] **2.1** Write `docs/style.md`: naming, error handling, when to panic, what a
      package must document.
- [ ] **2.2** Integer types, concepts, type traits, `move`, `forward`, `swap`, and the
      `std` declarations from task 0.4.
- [ ] **2.3** Panic with message and source location. `core` cannot print, so define the
      hook that `sys` fills in.
- [ ] **2.4** `Option` and `Result`, including move-only types and references.
- [ ] **2.5** `Span` and `Str`, with bounds checks that panic.

### `sys`

- [ ] **2.6** Design the interface first, with no system types or constants in it. Include
      an error type that `io::Error` can wrap.
- [ ] **2.7** Teach `cxx` to choose per-platform source files and link flags. Document the
      rule in `docs/manifest.md`.
- [ ] **2.8** macOS: program startup, exit, files, memory, clocks through `libSystem`.
- [ ] **2.9** Linux: the same through raw system calls, plus the symbols from task 0.8.
      Cover arm64 and x86-64.
- [ ] **2.10** Connect the panic hook. Leave threads and sockets for stage 4.

### `alloc`

- [ ] **2.11** Allocator interface and a general-purpose heap built on `sys` memory. Decide
      what happens when memory runs out.
- [ ] **2.12** Global `operator new` and `delete`, `Box`, `Rc`.

### `text` and `fmt`

- [ ] **2.13** `String`: growth, UTF-8 validation, iteration by code point.
- [ ] **2.14** Searching, splitting, trimming, and parsing of integers and
      floating-point numbers.
- [ ] **2.15** `fmt`: format strings checked at compile time, integers, text, width and
      alignment.
- [ ] **2.16** `fmt`: floating-point output that reads back exactly, and formatting of
      user-defined types.

### `io` and `test`

- [ ] **2.17** `Reader`, `Writer`, `io::Error` and buffering.
- [ ] **2.18** Standard streams, `print`, `println`, flushing at exit.
- [ ] **2.19** `test`: self-registering `Case`, assertions, filter and summary.
- [ ] **2.20** `cxx test [filter]`: read `[dev-dependencies]`, generate `main`, build all of
      `tests/` into one program, return nonzero on failure. Decide how a panic in one
      test is reported.
- [ ] **2.21** Write tests for all seven packages and run them in continuous integration.
      Add the test file to the `cxx new --lib` template.

**Done when** the README's "Hello, world!" program builds with a `path` dependency on
`io`, `cxx test` passes in all seven packages, and the Linux program uses no system
library.

## Stage 3: Repository support

### Versions

- [ ] **3.1** Write `docs/repository.md`: index format, package layout, checksum rules.
- [ ] **3.2** Parse and compare versions, including the rule for versions before 1.0.
- [ ] **3.3** Compute the package checksum over sorted file names and contents. Specify
      what is left out, such as `build/`, and how symbolic links are treated.

### Resolving and fetching

- [ ] **3.4** Read `~/.cxx/config.toml` and the index of a local repository.
- [ ] **3.5** Implement minimal version selection. Name both packages on a conflict.
- [ ] **3.6** Write and read `cxx.lock`. Keep locked versions until the manifest changes.
- [ ] **3.7** Skip yanked versions unless they are already locked.
- [ ] **3.8** Copy packages into `~/.cxx/` and verify checksums. Handle two `cxx` processes
      running at once.
- [ ] **3.9** Support `git` dependencies, recording the exact commit in `cxx.lock`.

### Publishing locally

- [ ] **3.10** Implement the publishing command chosen above: validate, compute the
      checksum, update the index. Reject `path` and `git` dependencies and existing
      versions.
- [ ] **3.11** Change the seven library packages to version requirements and publish them as
      0.1.0. Provide a way to use a local copy while developing a package.
- [ ] **3.12** Make `cxx new` templates depend on `io = "0.1"` and `test = "0.1"`.

### Rest of the manifest

- [ ] **3.13** `[features]`: combine across the build and define `CXX_FEATURE_*`.
- [ ] **3.14** `[target.<os>.dependencies]`.
- [ ] **3.15** `[profile.*]` settings.
- [ ] **3.16** Build the programs in `examples/`.
- [ ] **3.17** Test resolution with made-up repositories: shared dependencies, conflicts,
      yanked versions, wrong checksums, an outdated lockfile.

**Done when** the README example works exactly as written, with `io = "0.1"` taken from
the local repository, and the same lockfile gives the same versions on another machine.

## Stage 4: Rest of the library

Each package includes tests, documentation, an example and publication to `repo/`.

### Needed for self-hosting

- [ ] **4.1** `collections`: `Vec`, `Deque`, `Map`, `Set`. Decide on hashing and whether
      iteration order is fixed; the tool needs repeatable output.
- [ ] **4.2** `algo`: iterators, sorting, searching.
- [ ] **4.3** `fs`: files, directories, paths, temporary files, atomic rename.
- [ ] **4.4** `env`: arguments and environment variables on both systems.
- [ ] **4.5** `process`: start programs, redirect streams, wait for exit.

### Everything else

- [ ] **4.6** `time`: durations and clocks first, then dates.
- [ ] **4.7** `math`: bit operations and constants first, then elementary functions with
      stated accuracy.
- [ ] **4.8** `random`: system entropy and generators.
- [ ] **4.9** Add threads to `sys`. On Linux without libc this includes creating threads,
      their stacks and thread-local storage.
- [ ] **4.10** `sync`: `Atomic`, `Mutex`, `Condition`, `Arc`. Make the heap from task 2.11
      safe for threads.
- [ ] **4.11** `thread`: start, join, thread-local storage.
- [ ] **4.12** Add sockets to `sys`, then write `net`: addresses, TCP, UDP. Decide how host
      names are looked up on Linux without libc.
- [ ] **4.13** Review all public interfaces together for consistent names and errors.

**Done when** every package in the README table is published in `repo/` and passes its
tests on both systems. Stage 5 can start after task 4.5.

## Stage 5: Self-hosting

- [ ] **5.1** Turn the tool's TOML, JSON and SHA-256 code into packages that use the new
      library.
- [ ] **5.2** Write `cxx.toml` for `tool/`.
- [ ] **5.3** Port the internal layer from task 1.2 to `fs`, `env` and `process`.
- [ ] **5.4** Port the rest of the tool, one file group at a time. Fix gaps in the library,
      not in the tool.
- [ ] **5.5** Keep a copy of the old sources as bootstrap stage 0. Decide which features it
      must keep supporting.
- [ ] **5.6** Build bootstrap stage 1 with stage 0, then stage 2 with stage 1.
- [ ] **5.7** Build once more with stage 2 and compare: the two programs should be
      identical. Remove sources of difference such as absolute paths.
- [ ] **5.8** Run the full end-to-end tests with the self-built tool, and compare its speed
      with bootstrap stage 0.
- [ ] **5.9** Run the whole bootstrap in continuous integration, and document it for a new
      machine.

**Done when** the tool builds itself on both systems, the result is repeatable, and all
end-to-end tests pass.

## Stage 6: Remote repository

### Downloading

- [ ] **6.1** Extend `docs/repository.md` with the remote layout, archive format, caching
      and error handling.
- [ ] **6.2** Accept an `https://` address in `config.toml`. Download and cache index files.
- [ ] **6.3** Download and unpack archives, then verify checksums. Reject entries that
      would be written outside the package directory.
- [ ] **6.4** Build without a network when everything needed is already cached.
- [ ] **6.5** Write a script that turns `repo/` into a static site, and put it on a web
      server.
- [ ] **6.6** Test failures: lost connection, damaged archive, missing version.

### Publishing

- [ ] **6.7** Decide the package name policy, which is an open question in the README.
- [ ] **6.8** Design accounts, tokens and package ownership. Write down the security model.
- [ ] **6.9** Build the service: check identity, validate the package, store the archive,
      update the index.
- [ ] **6.10** Extend the publishing command to the remote service, and add yanking.
- [ ] **6.11** Publish the standard library and make the remote repository the default.

**Done when** a new machine with only Clang, Ninja and `cxx` can build the README example
from the remote repository, and a second author can publish a package.

## Later

Open questions from the README that no stage above depends on:

- [ ] GCC support
- [ ] Asynchronous I/O
- [ ] Wrapping C libraries
- [ ] Windows. Keep it in mind when designing `sys` in task 2.6.
