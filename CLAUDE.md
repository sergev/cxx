# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

`cxx` is a package manager and build tool for C++23, with its own standard library (no STL, libc++
or libc). [README.md](README.md) has the design, `docs/` the specifications, and
[Todo.md](Todo.md) the plan.

## Commands

Needs upstream Clang 21 or later and Ninja ([docs/toolchain.md](docs/toolchain.md)).

```
make                                  # build the tool: tool/build/cxx, about 10 seconds
make check                            # also: the tool builds itself with an identical result
make test                             # everything below, in debug and release
make update                           # write the file lists in tool/bootstrap again

tool/tests/e2e.sh [filter]            # end-to-end tests whose function name contains the filter
packages/test.sh [--release]          # unit tests of packages/, tool/ and examples/
packages/test.sh --sanitize address,undefined   # the same with sanitizers; docs/sanitizers.md
packages/manuals.py [name...]         # the manuals: names, links, and their examples
tool/tests/start.py                   # docs/start.md: its commands, files and output
make manual                           # the website: tool/build/manual/index.html; needs pandoc
packages/tls/tests/interop.py         # TLS against OpenSSL and a server that breaks the rules
packages/tls/tests/server_interop.py  # the same for our server
packages/http/tests/interop.py        # HTTP with TLS and proxies
packages/json/tests/suite.py <dir>    # the public tests for JSON; the script says where to get them
packages/toml/tests/suite.py <dir>    # the same for TOML
bench/run.py [filter]                 # the speed, compared with other libraries; docs/speed.md
fuzz/run.py [--seconds <n>] [target]  # changed input for all readers, on macOS; docs/fuzzing.md
```

For one package, work in its directory:

```
cd packages/text
../../tool/build/cxx test [filter]    # only tests whose names contain the filter
../../tool/build/cxx run --example <name>
```

To work on the tool, run `build/cxx build` and `build/cxx test` in `tool/`. The result is
`tool/build/debug/cxx`. Try it with `CXX_TOOL=$PWD/build/debug/cxx tests/e2e.sh`, and keep a working
`tool/build/cxx` until it passes.

- After adding, removing or renaming a source file of the tool or of a package that it uses, or
  changing an import there, run `make update`. Otherwise `make check` and CI fail. Never edit
  `tool/bootstrap/*.ninja` by hand.
- After changing what a package exports, change its manual `packages/<name>/README.md` too.
- Experiments must not touch the real `~/.cxx`. Set `CXX_HOME` to a temporary directory.
- All packages share the compiled library in `packages/*/build/{debug,release}*`; "Shared results"
  in docs/tool.md. To be sure that everything is compiled again, set `CXX_SHARED=0`.
- There is no formatter or linter.

CI runs `bootstrap.sh check` and all tests on macOS, Linux x86-64 and Linux arm64. Code in
`*.linux.*` files is not even compiled on macOS, and the other way round.

## Architecture

**The parts depend on each other in a circle.** The tool in `tool/` is an ordinary package, written
with the library in `packages/`, and it is what builds them all.
`tool/bootstrap/bootstrap.sh` breaks the circle: Ninja alone builds stage 1 from committed file
lists, and stage 1 builds the final tool. So a mistake in a low package such as `core` can break the
tool that is needed to test it, and a new compiler flag must go into both `bootstrap.sh` and
`tool/src/toolchain.cpp`. Packages that the tool uses cannot have features.

**Packages find each other through `workspace.toml`** (in `packages/`, `tool/` and `examples/`), which replaces
published versions by local directories. Projects elsewhere get
the published library from the web, unless `make publish` and `config.toml` give them this one.

**The library** has one module and one namespace per package, all with the same name, and no cycles.
Only `sys` talks to the operating system, and only it has code for one system. Packages that need no
heap do not import `alloc`. `src/lib.cppm` only re-exports partitions and describes the package.

**A build** goes through these partitions of the module `cxx` in `tool/src/`:

1. `manifest` and `package` read `cxx.toml` and find the source files.
2. `resolve.cpp` puts the dependencies together from `workspace`, `lock`, `select` (minimal version
   selection), and `fetch`, which gets them through `repository`, `download` and `archive`.
3. `toolchain` finds the compiler and has all flags.
4. `scan` runs `clang-scan-deps`; `units` checks the modules and imports against the manifests.
5. `ninja` writes `build.ninja`, with a hash of source, flags and imports in each object's name.
6. `build` connects these steps and runs Ninja; `shared` lets projects use the same results.

Everything except `main.cpp` is in the module, so that unit tests can use it. Files and programs are
used through `os`, which adds what the user should read to errors.

**Repositories** are an index (`index/<name>.toml`) and packages, in a local directory or on a web
server. The default is <https://cxxpkgs.github.io>, made with `tool/make-site.py`
and `tool/make-manuals.py`.
Each package has its own versions: see "Versions of the library" in docs/repository.md, and
`tool/release.py`.
[docs/repository.md](docs/repository.md) specifies both, including the strict rules for archives;
keep it and the code the same.

`crypto`, `x509` and `tls` are ported from other projects. Read [docs/tls.md](docs/tls.md) before
changing them.

## Code

[docs/style.md](docs/style.md) has the rules for names, errors, memory and tests, and
[docs/tool.md](docs/tool.md) those for messages of the tool. What differs most from usual C++:

- No exceptions, RTTI or `#include`. Failures return `Result`, mistakes of the caller panic.
- Types that own memory have no copy constructor; call `clone()`.
- Functions in a class inside a module are not `inline` by themselves. Mark short ones
  `constexpr` or `inline`; put long ones into `.cpp` files, because editing a `.cppm`
  recompiles all its importers.
- Tests are objects, `static test::Case name{"name", [] { ... }};`. All test files of a package are
  one program, so keep everything in them `static` or in an unnamed namespace.
- If the tool lacks something general, add it to the library and not to the tool.
- Comments and documents use short sentences and simple English, in lines of at most 100 characters.
