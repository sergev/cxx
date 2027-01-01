# cxx

A package manager and build tool for C++23, a new standard library to go with it,
and a source package format that ties the two together.

> **Status: early development.** All commands work, with a local repository. All packages of the
> standard library exist, and the tool is written with them and builds itself. It can download
> packages from a remote repository. The one at <https://cxxpkgs.github.io> is a trial.
> [Todo.md](Todo.md) has the plan. Commands, package names and file formats may change.

## Overview

The project has three parts:

1. **`cxx`**, a command-line tool that creates, builds, runs and tests C++23
   projects. It does for C++ what `cargo` does for Rust.
2. **A standard library** written from scratch as C++23 modules. It does not use, and
   is not compatible with, the STL, libc++ or libc.
3. **A package format and repository.** Packages are distributed as source and
   compiled on the user's machine. The repository starts as a local directory and
   later becomes a remote service.

The library is not bundled with the tool. Each of its components is an ordinary
package, fetched and compiled only when a project needs it.

A complete program looks like this:

```toml
# cxx.toml
[package]
name = "hello"
version = "0.1.0"

[dependencies]
io = "0.1"
```

```cpp
// src/main.cpp
import io;

int main() {
    io::println("Hello, world!");
}
```

```
$ cxx run
Hello, world!
```

### Goals

- A new project builds with no configuration beyond a short manifest.
- Code is shared through `import`, never through `#include`.
- The same sources and lockfile always select the same dependencies.
- Library components are small, independent and replaceable.

### Non-goals

- Source or binary compatibility with the existing C++ standard library.
- Binary packages or a stable ABI. Everything is built from source with one compiler
  and one set of flags.
- Building existing CMake or Autotools projects.

### Requirements

The first version supports Clang only, on macOS and Linux. It needs upstream LLVM 23 or
later, including `clang-scan-deps` and, on Linux, LLD; and [Ninja](https://ninja-build.org).
[docs/toolchain.md](docs/toolchain.md) explains how to install them.

To build the tool itself, run `make`. The result is `tool/build/cxx`, and `make install` copies it
to `/usr/local/bin`. Then run `make publish` once, which puts the library into the local
repository. The [Makefile](Makefile) lists the other targets, such as `make test`.

## The `cxx` tool

### Commands

| Command | Purpose |
|---|---|
| `cxx new <name> [--lib]` | Create a package |
| `cxx build [--release]` | Compile the package and its dependencies |
| `cxx run [--release] [--example <name>] [-- args...]` | Build, then run the program or an example |
| `cxx test [--release] [filter]` | Build and run the tests |
| `cxx publish` | Add the package to the repository |

**`cxx new`** creates a directory with a manifest, a source file and a `.gitignore`.
By default the package is a program that prints a greeting. With `--lib` it is a
library with one exported function and one test. It refuses to overwrite an existing
directory.

**`cxx build`** compiles whatever is out of date. The default is a debug build;
`--release` turns on optimization. Results go to `build/debug/` or `build/release/`.

**`cxx run`** builds the program and runs it. Arguments after `--` are passed to the
program, and its exit status becomes the exit status of `cxx`. With `--example <name>`, it
runs `examples/<name>.cpp` instead.

**`cxx test`** compiles every file in `tests/` into one test program, together with a
generated `main`, and runs it. With a filter, only tests whose names contain that text
are run. The exit status is nonzero if any test fails.

### How a build works

1. **Read** `cxx.toml`.
2. **Resolve** dependencies to exact versions, or take them from `cxx.lock`.
3. **Fetch** missing packages into `~/.cxx/` and verify their checksums.
4. **Scan** the sources with `clang-scan-deps` to learn which modules each file
   provides and imports.
5. **Generate** `build.ninja` with every file in dependency order.
6. **Run Ninja**, which compiles in parallel and links the result.

A package may import only the packages listed in its own manifest. `cxx` checks this
after the scan, so a missing dependency is reported by name instead of as a compiler
error.

Compiled modules are specific to a compiler and its flags. Each one is stored under a
hash of its source, flags, compiler version and dependencies, so switching between
configurations never picks up a stale file.

Every package is compiled with these base flags:

```
-std=c++23 -nostdinc -fno-exceptions -fno-rtti -fno-math-errno
```

The language standard is the same for every package in a build, because Clang does not
mix modules compiled for different standards. A manifest cannot change it.

On macOS, programs are linked with `-nostdlib++` and use only `libSystem`, which is the
supported interface to the kernel. On Linux they are linked with `-static -nostdlib` and
use no system library at all.

### Choosing versions

Versions follow [semantic versioning](https://semver.org). A requirement such as
`"1.2"` means "1.2.0 or any later compatible version", so 1.9 is acceptable and 2.0
is not. Before 1.0, a change of minor version counts as incompatible.

`cxx` uses minimal version selection, as Go does: for each package it takes the
highest of the minimum versions requested. This is simple and predictable, and a new
release never changes an existing build by itself.

A build contains **exactly one version of each package**. If two dependencies need
incompatible versions of a third, the build stops and names both. Rust can link both
versions, but in C++ they would define the same module and the same symbols.

`cxx.lock` records the selected versions and their checksums. Commit it to version
control.

### Bootstrapping

The tool is written in C++23 with the standard library below, and is built by itself. A new
machine has neither, so `tool/bootstrap/bootstrap.sh` builds it twice:

- **Stage 1** is built by Ninja alone, from a list of all source files that is kept in Git.
- **Stage 2** is the same tool, built by stage 1. This is the finished tool. If it builds itself
  once more, the result is identical.

[docs/tool.md](docs/tool.md) has the details.

## The standard library

### Design rules

- **One package, one module, one namespace**, all with the same name. Package `io`
  provides `import io;` and the names in `io::`.
- **No cycles.** A package depends only on packages below it.
- **Only `sys` talks to the operating system.** Porting to a new platform means
  porting `sys`. System types and constants do not appear in any other package's
  interface.
- **Errors are values.** An operation that can fail returns `Result<T, E>`. A value
  that may be absent is an `Option<T>`. There are no exceptions.
- **Bugs panic.** An out-of-range index or a broken invariant stops the program with a
  message and a source location.
- **Allocation is visible.** Packages that do not need the heap do not depend on
  `alloc`.

### Packages of the library

| Package | Contents | Depends on |
|---|---|---|
| `core` | `Option`, `Result`, `Str`, `Span`, integer types, concepts, `move`, hashes, panic | none |
| `sys` | Files, memory, clocks, threads and sockets at system-call level; program startup | `core` |
| `alloc` | Allocator interface, `Box`, `Rc` | `core`, `sys` |
| `text` | Growable UTF-8 `String`, searching, splitting, number parsing | `alloc` |
| `collections` | `Vec`, `Map`, `Set`, `Deque` | `alloc` |
| `algo` | Iterators, sorting, searching | `core` |
| `fmt` | Type-safe formatting | `text` |
| `io` | `Reader`, `Writer`, buffering, standard streams, `println` | `sys`, `fmt` |
| `fs` | Files, directories, paths | `io`, `env` |
| `env` | Arguments, environment variables | `sys`, `text` |
| `process` | Starting and controlling other programs | `io`, `env` |
| `time` | Durations, clocks, dates | `sys` |
| `sync` | `Atomic`, `Mutex`, `Condition`, `Arc` | `alloc`, `time` |
| `thread` | Starting threads and waiting for them | `sync`, `time` |
| `math` | Elementary functions, constants, bit operations | `core` |
| `random` | Random number generators, system entropy | `sys` |
| `net` | Addresses, TCP, UDP | `io`, `time` |
| `crypto` | Hashes, encryption, key exchange, checking of signatures | `sys` |
| `x509` | Certificates of servers, and the authorities that the system trusts | `crypto`, `process`, `time` |
| `zlib` | Compression in the formats deflate, zlib and gzip; CRC-32 | `collections` |
| `tls` | Secure connections to servers, with TLS 1.3 and 1.2 | `x509` |
| `http` | Getting files from web servers | `tls`, `net` |
| `test` | Test cases and assertions | `io` |

The table lists only the main dependencies; each manifest lists every package that
is imported directly. The comment at the start of `src/lib.cppm` describes a package, and
`examples/` shows it at work. Packages such as JSON and regular expressions belong in the
repository, but not in the standard set.

Nobody has audited `crypto`, `x509` and `tls` yet. [docs/tls.md](docs/tls.md) tells where they come
from and what is tested.

A short example of the intended style:

```cpp
import core;
import fs;
import io;

core::Result<core::usize, io::Error> count_bytes(core::Str path) {
    auto text = fs::read_text(path);
    if (!text)
        return text.error();
    return text->size();
}
```

### The `std` exception

The compiler itself requires a few types to be in namespace `std`:
`std::initializer_list` for braced lists, `std::strong_ordering` and related types for
`<=>`, `std::coroutine_traits` and `std::coroutine_handle` for coroutines, and
`std::align_val_t` for allocating types with a large alignment. `core` defines these and
nothing else in `std`. They are declared `extern "C++"`, so they do not belong to the
module. No package may be called `std`.

## Packages

### Layout

```
greet/
    cxx.toml          manifest
    cxx.lock          exact dependency versions (generated)
    src/
        lib.cppm      library: the package's module interface
        main.cpp      program: contains main()
        parse.cppm    another part of the module
    tests/
        greet.cpp     tests
    examples/
        hello.cpp     example programs
    build/            output (generated, not committed)
```

A package has `src/lib.cppm`, `src/main.cpp` or both. If it has both, the program
imports the library like any other user. The module name must match the package name:

```cpp
// src/lib.cppm
export module greet;
export import :parse;       // re-export src/parse.cppm
import core;

export namespace greet {
    int add(int a, int b) { return a + b; }
}
```

Other files in `src/` are partitions of the same module:

```cpp
// src/parse.cppm
export module greet:parse;
```

### Manifest

```toml
[package]
name = "greet"
version = "0.1.0"
description = "Friendly greetings"
license = "MIT"

[dependencies]
core = "0.1"                                    # from the repository
text = { path = "../text" }                     # from a local directory
color = { git = "https://example.com/color.git", tag = "v0.3.0" }

[dev-dependencies]                              # only for tests and examples
test = "0.1"

[features]
default = []
unicode = []                                    # defines CXX_FEATURE_UNICODE

[target.linux.dependencies]                     # only on Linux
epoll = "0.1"

[profile.release]
opt-level = 3
debug = false
```

Names use lowercase letters, digits and underscores, because each is also a C++
identifier. They do not include an owner: each name exists once in a repository
([rules](docs/repository.md#names)). A package with `path` or `git` dependencies cannot be published.

The features in `default` are always enabled. A dependency can ask for others with
`text = { version = "0.1", features = ["unicode"] }`, and `--features` enables those of the
main package. A feature enabled by any package in the build is enabled for all of them, so
features should only add functionality.

There are no build scripts in the first version. Building a downloaded package never
runs code from that package.

### Tests

Modules cannot export macros, so tests are objects that register themselves:

```cpp
// tests/greet.cpp
import greet;
import test;

static test::Case adds{"adds", [] {
    test::equal(greet::add(2, 2), 4);
}};
```

Tests use the package through its exported interface. All test files become one program, so
names in different files must not clash: `static` and unnamed namespaces take care of that.

An assertion that fails is reported with its place and its values, and the test goes on. A
panic ends the test, but not the other tests.

## Repositories

A repository has two parts: a small **index** that describes every version, and the
**packages** themselves. Resolving dependencies reads only the index.

### Local repository

The first repository is a plain directory on the user's machine, by default `~/.cxx/repo`:

```
~/.cxx/repo/
    index/
        core.toml
        io.toml
    packages/
        core/
            0.1.0/        complete source package
        io/
            0.1.0/
```

[docs/repository.md](docs/repository.md) has the details. `cxx publish` adds a package to it. The version comes from the package's `cxx.toml`, and
nobody edits these files by hand. Versions are kept side by side, because different
projects may need different ones.

Each index file lists the published versions of one package:

```toml
# index/io.toml
[[version]]
version = "0.1.0"
checksum = "sha256:..."
yanked = false
dependencies = { sys = "0.1", fmt = "0.1" }
```

The checksum covers the names and contents of the package's files, not an archive, so
it is the same in a local and a remote repository.

`~/.cxx/config.toml` can select another repository:

```toml
[repository]
default = "/home/me/shared/repo"    # or an address with https://
```

### Remote repository

The remote repository has the same structure, served over HTTPS. The one difference is
that each package version is a compressed archive:

```
https://<host>/index/io.toml
https://<host>/packages/io/0.1.0.zip
```

Downloading needs only static files, so any web server or CDN can act as a mirror. A
service is needed only for publishing: it checks the author's identity, validates the
package and updates the index. [docs/publishing.md](docs/publishing.md) has the
design.

- **Published versions never change.** A fix requires a new version.
- **Versions are yanked, not deleted.** New builds avoid a yanked version, but
  projects that already have it in `cxx.lock` continue to work.

## Source tree

```
cxx/
    README.md
    tool/         the cxx command
    packages/     the standard library: core/, sys/, alloc/ and so on
    extra/        packages that the tool needs, outside the standard library: toml/, json/
    docs/         detailed specifications
```

Each directory in `packages/` and `extra/` is an ordinary package. Its version is only in its
`cxx.toml`, not in the path. After a fresh clone, `packages/publish.sh` publishes the library
to the local repository, so that other projects can use it. The packages themselves use each
other directly, because of the file `packages/workspace.toml`.

## Roadmap

1. **Stage 0 tool:** `new`, `build` and `run`, with `path` dependencies only.
2. **First library milestone:** `core`, `sys`, `alloc`, `text`, `fmt`, `io`, `test`.
3. **Repository support:** `cxx test`, version resolution, `cxx.lock`, the local
   repository.
4. **Rest of the library.**
5. **Self-hosting:** the tool is ported to the new library and builds itself.
6. **Remote repository:** downloads over HTTPS, then publishing.

## Open questions

- **GCC.** Supporting it means a second module format, other flags and other
  built-ins. When is that worthwhile?
- **Asynchronous I/O.** Should it be a separate family of packages based on
  coroutines, or part of `io` and `net`?
- **C libraries.** How does a package wrap an existing C library when headers and
  build scripts are not available?
- **Windows.** What must `sys` look like to allow a port?
