# cxx

A package manager and build tool for C++23, a new standard library to go with it,
and a source package format that ties the two together.

> **Status: early development**, but usable on macOS and Linux. The tool builds itself, and is
> written with the standard library, which has 27 packages. They can be downloaded from
> <https://cxxpkgs.github.io>, where published versions never change. Commands and file formats
> still can. Only the authors of this project can publish there so far. [Todo.md](Todo.md) has the
> plan.

## Overview

The project has three parts:

1. **`cxx`**, a command-line tool that creates, builds, runs and tests C++23
   projects. It does for C++ what `cargo` does for Rust.
2. **A standard library** written from scratch as C++23 modules. It does not use, and
   is not compatible with, the STL, libc++ or libc.
3. **A package format and repository.** Packages are distributed as source and
   compiled on the user's machine. A repository is a local directory, or a set of files
   on a web server.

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

It supports Clang only, on macOS 14.4 or later and on Linux. It needs upstream LLVM 21 or
later, including `clang-scan-deps` and, on Linux, LLD; and [Ninja](https://ninja-build.org).
[docs/toolchain.md](docs/toolchain.md) explains how to install them.

### Getting started

[docs/start.md](docs/start.md) goes from an empty machine to a program with a dependency and a test.
This is the short form.

Download the tool for your system, and put it into a directory that is in your `PATH`:

```
mkdir -p ~/.local/bin
curl -fL https://github.com/sergev/cxx/releases/latest/download/cxx-$(uname -s)-$(uname -m).tar.gz |
    tar -xz -C ~/.local/bin cxx
```

There are programs for macOS on arm64, and for Linux on x86-64 and arm64. They and their checksums
are also on the page with [all releases](https://github.com/sergev/cxx/releases). On macOS, prefer
`curl` to a browser: the system refuses to start programs from a browser that Apple has not checked.

Or build it from a clone of this repository:

```
make                # the result is tool/build/cxx
make install        # copies it to ~/.local/bin; BINDIR=... selects another directory
```

Then create and run a program. The library is downloaded when it is needed:

```
cxx new hello
cd hello
cxx run
```

The [Makefile](Makefile) lists the other targets, such as `make test`.

## The `cxx` tool

### Commands

| Command | Purpose |
|---|---|
| `cxx new <name> [--lib]` | Create a package |
| `cxx add <name>[@<version>]... [--dev]` | Add dependencies to `cxx.toml` |
| `cxx remove <name>...` | Remove dependencies from `cxx.toml` |
| `cxx update [<name>...]` | Ask for the newest compatible versions |
| `cxx tree [<name>]` | Show which packages are used, or who needs one |
| `cxx build [--release]` | Compile the package and its dependencies |
| `cxx check` | Find errors in all files, without making a program |
| `cxx run [--release] [--example <name>] [-- args...]` | Build, then run the program or an example |
| `cxx test [--release] [filter]` | Build and run the tests |
| `cxx clean` | Remove the directory `build/` |
| `cxx install <name>[@<version>]...` | Build programs from the repository, into `~/.cxx/bin` |
| `cxx publish` | Add the package to the local repository |

**`cxx new`** creates a directory with a manifest, a source file and a `.gitignore`.
By default the package is a program that prints a greeting. With `--lib` it is a
library with one exported function and one test. It refuses to overwrite an existing
directory.

**`cxx add`** asks for the newest published version, unless the name is followed by another, such as
`io@0.1`. For a package that is there already, this changes the version. `--dev` puts the package
into `[dev-dependencies]`, for tests and examples only. If the packages do not fit together,
`cxx.toml` stays as it was. **`cxx remove`** removes packages from all sections. Both keep comments.

**`cxx update`** raises the versions in `cxx.toml` to the newest compatible ones, for all
dependencies or only those that are named. It also tells which packages have newer versions that are
not compatible.

**`cxx tree`** shows all packages with their versions, below the packages that use them. With a
name, it shows the opposite: who needs this package, and which version they ask for. The highest of
these is used. Only packages for the present system are shown.

**`cxx install`** builds the newest version of a program from the repository with `--release`, and
puts it into `~/.cxx/bin`. Add this directory to your `PATH`. Run it again to get a newer version.
To remove the program, delete the file.

[docs/changes.md](docs/changes.md) lists what is new in each version.

**`cxx build`** compiles whatever is out of date. The default is a debug build;
`--release` turns on optimization. Results go to `build/debug/` or `build/release/`.

**`cxx check`** finds the errors in all files of the package, also in tests and examples, and not
only the first ones. It makes no program, and after a small change it needs about half the time of a
build. It does not find what only the linker notices, such as a function without a body.
**`cxx clean`** removes `build/`, with the results of everything.

**`cxx run`** builds the program and runs it. Arguments after `--` are passed to the
program, and its exit status becomes the exit status of `cxx`. With `--example <name>`, it
runs `examples/<name>.cpp` instead.

**`--sanitize address,undefined`** lets the program look for its own mistakes, such as memory that
is used after it was returned. [docs/sanitizers.md](docs/sanitizers.md) says what works on which
system.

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

Each build also writes `build/compile_commands.json`, so that editors with `clangd` can show errors
and find definitions. [docs/editors.md](docs/editors.md) says how to set it up.

A package may import only the packages listed in its own manifest. `cxx` checks this
after the scan, so a missing dependency is reported by name instead of as a compiler
error.

Compiled modules are specific to a compiler and its flags. Each one is stored under a
hash of its source, flags, compiler version and dependencies, so switching between
configurations never picks up a stale file.

Every package is compiled with these base flags:

```
-std=c++23 -nostdinc -fno-exceptions -fno-rtti -fno-math-errno -fmodules-reduced-bmi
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

![The packages in rows; each uses only packages in the rows below it](tool/site/packages.svg)

| Package | Contents | Depends on |
|---|---|---|
| [`core`](packages/core/README.md) | `Option`, `Result`, `Str`, `Span`, integer types, concepts, `move`, hashes, panic | none |
| [`sys`](packages/sys/README.md) | Files, memory, clocks, threads and sockets at system-call level; program startup | `core` |
| [`alloc`](packages/alloc/README.md) | Allocator interface, `Box`, `Rc` | `core`, `sys` |
| [`text`](packages/text/README.md) | Growable UTF-8 `String`, searching, splitting, number parsing | `alloc` |
| [`collections`](packages/collections/README.md) | `Vec`, `Map`, `Set`, `Deque` | `alloc` |
| [`algo`](packages/algo/README.md) | Iterators, sorting, searching | `core` |
| [`fmt`](packages/fmt/README.md) | Type-safe formatting | `text` |
| [`io`](packages/io/README.md) | `Reader`, `Writer`, buffering, standard streams, `println` | `sys`, `fmt` |
| [`fs`](packages/fs/README.md) | Files, directories, paths | `io`, `env` |
| [`env`](packages/env/README.md) | Arguments, environment variables | `sys`, `text` |
| [`cli`](packages/cli/README.md) | Options and commands of programs, with help text | `io`, `env` |
| [`process`](packages/process/README.md) | Starting and controlling other programs, and signals such as Ctrl-C | `io`, `env` |
| [`time`](packages/time/README.md) | Durations, clocks, dates, time zones | `sys`, `env`, `collections` |
| [`sync`](packages/sync/README.md) | `Atomic`, `Mutex`, `SharedMutex`, `Channel`, `Condition`, `Arc` | `collections`, `time` |
| [`thread`](packages/thread/README.md) | Starting threads and waiting for them, and a pool of threads | `sync`, `time` |
| [`math`](packages/math/README.md) | Elementary functions, constants, bit operations | `core` |
| [`random`](packages/random/README.md) | Random number generators, system entropy | `sys` |
| [`net`](packages/net/README.md) | Addresses, TCP, UDP | `io`, `time` |
| [`crypto`](packages/crypto/README.md) | Hashes, encryption, key exchange, signatures | `sys` |
| [`x509`](packages/x509/README.md) | Certificates of servers, and the authorities that the system trusts | `crypto`, `process`, `time` |
| [`regex`](packages/regex/README.md) | Regular expressions, whose time grows only linearly | `collections`, `text`, `sync` |
| [`zlib`](packages/zlib/README.md) | Compression in the formats deflate, zlib and gzip; CRC-32 | `collections` |
| [`json`](packages/json/README.md) | Reading and writing JSON | `collections`, `fmt` |
| [`toml`](packages/toml/README.md) | Reading configuration files in TOML | `collections`, `time` |
| [`tls`](packages/tls/README.md) | Secure connections to servers with TLS 1.3 and 1.2, and to clients with TLS 1.3 | `x509` |
| [`http`](packages/http/README.md) | A client for web servers, and a server | `tls`, `net`, `zlib` |
| [`test`](packages/test/README.md) | Test cases and assertions | `io` |

The table lists only the main dependencies; each manifest lists every package that
is imported directly. Each package has a manual, which <https://cxxpkgs.github.io> shows too.

`crypto`, `x509` and `tls` had one review, and no complete audit; the newest parts, such as the
server, had none. [docs/tls.md](docs/tls.md) tells
where they come from, what was found, and what is tested.

[`examples/`](examples/README.md) has four complete programs: a search in files, a downloader and
two servers. This is a short example of the intended style:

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

There are no build scripts. Building a downloaded package never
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

A local repository is a plain directory on the user's machine, such as `~/.cxx/repo`:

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

[docs/repository.md](docs/repository.md) has the details. `cxx publish` adds a package to it.
The version comes from the package's `cxx.toml`, and nobody edits these files by hand.
Versions are kept side by side, because different projects may need different ones.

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

`cxx` uses <https://cxxpkgs.github.io>, unless `~/.cxx/config.toml` selects another repository:

```toml
[repository]
default = "/home/me/.cxx/repo"      # or an address with https://
```

### Remote repository

A remote repository has the same structure, served over HTTPS. The one difference is
that each package version is a zip archive:

```
https://cxxpkgs.github.io/index/io.toml
https://cxxpkgs.github.io/packages/io/0.1.0.zip
```

`cxx` downloads and unpacks these itself, and checks each package against the checksum in the
index. A project with a `cxx.lock` builds without a network if its packages were downloaded before.

Only static files are needed, so any web server or CDN can act as a mirror.
[tool/make-site.py](tool/make-site.py) makes them from a local repository. `cxx publish` cannot add
to a remote repository yet; [docs/publishing.md](docs/publishing.md) has a design for that.

- **Published versions never change.** A fix requires a new version.
- **Versions are yanked, not deleted.** New builds avoid a yanked version, but
  projects that already have it in `cxx.lock` continue to work.

## Source tree

```
cxx/
    README.md
    tool/         the cxx command
    packages/     the standard library: core/, sys/, alloc/ and so on
    examples/     four complete programs: examples/README.md
    bench/        compares the speed with libc++, zlib and OpenSSL: docs/speed.md
    fuzz/         feeds changed input to all readers: docs/fuzzing.md
    docs/         detailed specifications
```

Each directory in `packages/` is an ordinary package. Its version is only in its
`cxx.toml`, not in the path. `make publish` puts the library into a local
repository, so that other projects can use it as it is here. The packages themselves use each
other directly, because of the file `packages/workspace.toml`.

## Roadmap

These parts are finished:

1. The tool: `new`, `build`, `run`, `test` and `publish`.
2. The standard library.
3. Local repositories, the choice of versions, and `cxx.lock`.
4. The tool is written with the library and builds itself.
5. Downloads from a remote repository.
6. A first release of the library and the tool.

Next come packages by other authors.
[Todo.md](Todo.md) has the tasks, and the open questions: C libraries, Windows and GCC.
[docs/async.md](docs/async.md) tells why there is no asynchronous I/O.
