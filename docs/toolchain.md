# Toolchain

What `cxx` needs from the compiler, and how it uses it. Everything here was tried with
Clang 23.1.8 unless it says otherwise.

## Required versions

| Tool | Minimum |
|---|---|
| Clang, with `clang-scan-deps` | 21 |
| LLD (Linux only) | same as Clang |
| Ninja | 1.11 |

Clang 21 is the oldest version tested, not the oldest that could work. It was tried with 21.1.8
on Ubuntu 26.04, on `x86_64` only; CI uses Clang 23. Raise the minimum
deliberately, and never above what the package managers below provide.

The library relies on these C++23 features, all of which Clang 21 supports: deducing
`this`, `if consteval`, temporaries that live for the whole range-`for` loop, static
`operator()`, `operator[]` with several arguments, and `[[assume]]`.

Supported targets are `arm64` on macOS, and `aarch64` and `x86_64` on Linux.
The library needs macOS 14.4 or later, because of the functions that let threads wait.

## Installing

**macOS.** Apple's Clang has no `clang-scan-deps`, so install LLVM from Homebrew:

```
brew install llvm ninja
```

Homebrew does not put LLVM on `PATH`. The tools are in `$(brew --prefix llvm)/bin`.
The Command Line Tools (`xcode-select --install`) are also needed, for the SDK.

**Debian and Ubuntu.** Use the packages from [apt.llvm.org](https://apt.llvm.org):

```
sudo apt install wget gnupg lsb-release
wget https://apt.llvm.org/llvm.sh
sudo bash llvm.sh 23
sudo apt install clang-tools-23 ninja-build
```

`clang-scan-deps` is in `clang-tools-23`. The programs have a version suffix, such as
`clang++-23`. On Ubuntu 24.04, `llvm.sh` also needs the package `software-properties-common`.
CI follows these steps on empty machines with Debian 13 and Ubuntu 24.04; see
[start.md](start.md).

Ubuntu 26.04 has Clang 21 in its own packages, which is enough:

```
sudo apt install clang-21 clang-tools-21 lld-21 ninja-build
```

**pandoc** makes the website from the manuals. Only `make manual`, releases and the end-to-end tests need
it: `brew install pandoc` or `sudo apt install pandoc`. Version 3.1 or later is enough.

## Compiling modules

A library `greet` has an interface `lib.cppm` and a partition `parse.cppm`, and `main.cpp`
imports it. `$FLAGS` stands for the base flags in the README.

```
# partition: writes the compiled module (.pcm) and the object file together
clang++ $FLAGS -fmodule-output=greet-parse.pcm -c parse.cppm -o greet-parse.o

# interface: needs the partition
clang++ $FLAGS -fmodule-file=greet:parse=greet-parse.pcm \
        -fmodule-output=greet.pcm -c lib.cppm -o greet.o

# ordinary source file
clang++ $FLAGS -fmodule-file=greet=greet.pcm -fmodule-file=greet:parse=greet-parse.pcm \
        -c main.cpp -o main.o

# link every object file, including those of the modules
clang++ -nostdlib++ greet-parse.o greet.o main.o -o hello
```

- **List indirect imports too.** Each command needs a `-fmodule-file` for every module it
  reaches, including partitions and modules imported only by other modules.
- **Clang does not notice outdated modules.** It gives no error if a source file changed
  after its `.pcm` was made, or if the `.pcm` was built with another `-O` level or other
  `-D` options. `cxx` must track this itself.
- **Clang does notice a different `-std`,** and refuses to load the module.
- **Always use `-fmodules-reduced-bmi`.** It is the default since Clang 22. Without it, Clang 21
  makes the object file of an interface from its `.pcm` and not from the source. This loses `asm`
  outside of functions without a warning, and puts the name of the `.pcm` into the program.
- **The output is repeatable.** Compiling the same file twice gives identical `.pcm` files.

## clangd

Tried with clangd 23.1.8 and a program with 78 files, 51 of them modules.

- **With `-fmodule-file` for compiled modules that exist, it works as it is**: errors, definitions
  in other packages, explanations, and completion of members. It opens a file in less than 0.1
  seconds. But it does not complete names after `io::`, and does not notice a changed module until
  the next build.
- **With `--experimental-modules-support`** it compiles modules itself when they are saved, and
  completes these names too. It needs about half a second more for the first file.
- Without `-fmodule-file`, only the experimental way works. So `cxx` writes them, and both work.
- It looks for `compile_commands.json` above each file, also in directories `build`. So it finds
  nothing for packages in `~/.cxx`, unless `--compile-commands-dir` names the place. The
  experimental way needs this too; without it, it falls back to the compiled modules.
- Like the compiler, it only reads modules from its own version.

[editors.md](editors.md) says how to set it up.

## Scanning dependencies

```
clang-scan-deps -format=p1689 -compilation-database compile_commands.json
```

This scans all files in one run. The JSON it prints is saved as a sample in
[tool/tests/data/p1689.json](../tool/tests/data/p1689.json). To scan one file, put its
compile command after `--` instead.

- `primary-output` is the object file, and identifies the source file in the result.
- `provides` and `requires` are left out when empty.
- `source-path` in `requires` appears only if the providing file was part of the same scan.
- `is-interface` is false for an internal partition (`module greet:detail;`). An
  implementation file (`module greet;`) provides nothing and requires `greet`.
- Syntax errors are ignored: the scan succeeds and the compiler reports them later.
- An `#include` that is not found makes the scan fail with status 1. Since `-nostdinc` is
  always used, this is where a stray `#include <...>` is caught.

## Types the compiler requires in `std`

These work when `core` defines them inside `export extern "C++" { namespace std { ... } }`:

| Type | Needed for |
|---|---|
| `std::initializer_list` | Braced lists, and range-`for` over them |
| `std::partial_ordering`, `weak_ordering`, `strong_ordering` | `<=>`, including `= default` |
| `std::coroutine_traits`, `std::coroutine_handle` | Coroutines |
| `std::align_val_t` | Defining `operator new` for types with a large alignment |

Braced lists, defaulted `<=>` on integer and floating-point members, and a generator
coroutine were compiled and run at `-O0` and `-O2`, in a file that imports the module.

- A coroutine allocates its frame with the global `operator new`, so a program that uses
  one also needs `alloc`.
- Clang accepts the definitions without `extern "C++"` too. Keep it, so that the types have
  their ordinary symbol names and do not belong to `core`.
- Structured bindings work on structs with public members. Other types would need
  `std::tuple_size` and `std::tuple_element`, so avoid needing them.

## Placement `new`

Placement `new` is a function in the global namespace, so nothing has to be added to `std`.
`core` exports it:

```cpp
export extern "C++" {
    inline constexpr void* operator new(decltype(sizeof(0)), void* p) noexcept { return p; }
    inline constexpr void operator delete(void*, void*) noexcept {}
}
```

It cannot be used at compile time in C++23; only `std::construct_at` can. Types that must
work in `constexpr` code, such as `Option`, should keep the value in a `union` member and
start its life in a constructor initializer. This was tried and works.

## Source locations

`__builtin_source_location()` needs `std::source_location`, but the separate built-ins do
not. As default arguments they give the caller's position:

```cpp
struct Location {
    const char* file;
    unsigned line;
    const char* function;
    static consteval Location here(const char* file = __builtin_FILE(),
                                   unsigned line = __builtin_LINE(),
                                   const char* function = __builtin_FUNCTION()) {
        return {file, line, function};
    }
};

[[noreturn]] void panic(Str message, Location at = Location::here());
```

- It works across modules, in templates, and for `operator[]`, which may have default
  arguments since C++23. Other operators, such as `*` and `->`, may not, so they cannot
  report the caller's position this way.
- `__builtin_FILE()` is the path exactly as given to the compiler. Pass relative paths, so
  that the output does not depend on where the project is.

## Inlining across modules

A function defined inside a class is **not** implicitly `inline` in a module, and its body
is not available to importing files. Even at `-O2`, calls to it are real calls. Mark small
functions `inline` or `constexpr`; templates need nothing.

## macOS without headers

A program that declares the `libSystem` functions it uses, and includes nothing, compiles
with `-nostdinc` and links with:

```
clang++ -nostdlib++ sys.o main.o -o hello
```

`otool -L` shows `libSystem` as the only library. Global constructors and destructors run
without extra work.

- `errno` is the function `int* __error()`.
- The program's arguments are available anywhere from `_NSGetArgc()` and `_NSGetArgv()`.
- Declare `open` and other variadic functions with `...`. On arm64 they receive these
  arguments differently, so a declaration with fixed parameters compiles but fails.
- Homebrew's Clang finds the SDK through its own configuration file. `cxx` should ignore
  that file with `--no-default-config` and pass `-isysroot "$(xcrun --show-sdk-path)"`, so
  that every Clang behaves the same.

## Linux without libc

```
clang++ --target=aarch64-linux-gnu -fuse-ld=lld -static -nostdlib sys.o main.o -o hello
```

The result is a static program with no libraries. It was cross-compiled on macOS for
`aarch64` and `x86_64`, and run as the init process of Alpine's Linux 7.3 kernel in QEMU.

`sys` has to provide what libc normally does:

- **`_start`**, in assembly: pass the original stack pointer to a C++ function and align
  the stack to 16 bytes. The stack holds `argc`, `argv`, a null, then the environment.
- **Global constructors:** call each function from `__init_array_start` to
  `__init_array_end`, which the linker defines. Modules with global variables use this
  too.
- **Global destructors:** `__cxa_atexit` records them, and `exit` runs them in reverse
  order.
- **System calls**, in inline assembly. A result from -4095 to -1 is a negated error
  number. The call numbers differ between the two architectures, and `aarch64` has only
  the newer calls, such as `openat` but not `open`.

Such a program loads at a fixed address. A position-independent one (`-static-pie`) would
have to relocate itself in `_start`; that has not been tried.

On macOS, `cxx` also links with `-Wl,-no_exported_symbols`. The package `alloc` defines `operator
new`. If a program exports it, the system replaces every use of `operator new` in its own libraries
when the program starts, and each start takes three times as long.

## Functions the compiler calls by itself

Clang emits calls to these even when the source does not mention them. "Supply" means that
`sys` defines them.

| Functions | macOS | Linux |
|---|---|---|
| `memcpy`, `memmove`, `memset`, `memcmp` | in `libSystem` | supply |
| `bcmp`, `strlen`, from optimized comparisons and loops | in `libSystem` | supply |
| `__cxa_atexit`, `__dso_handle`, for global destructors | in `libSystem`, linker | supply |
| `__cxa_guard_acquire`, `__cxa_guard_release`, for `static` variables in functions | supply | supply |
| `__cxa_pure_virtual` | supply | supply |
| `__divti3`, `__modti3`, `__udivti3`, `__umodti3`, for 128-bit division | in `libSystem` | supply |
| `__floattidf`, `__fixdfti` and similar, between 128-bit integers and `double` | in `libSystem` | supply |
| `operator new`, `operator delete` | `alloc` | `alloc` |
| `fmod`, and `floor` on `x86_64` | in `libSystem` | `math` |
| `__cxa_thread_atexit`, for `thread_local` destructors | not needed | supply |

Everything marked "supply" is in `runtime.cpp`, `runtime.linux.cpp` and `system.linux.cpp` in
`packages/sys/src`, and is tested on all three targets in debug and release builds.

- **Keep the static-variable guards.** `-fno-threadsafe-statics` would remove them, but
  would also make such variables unsafe once there are threads.
- **Mark the memory functions `[[clang::no_builtin]]`.** Otherwise Clang could turn the loop
  inside `memcpy` into a call to `memcpy`.
- **Virtual destructors need `operator delete`,** even for objects that are never on the
  heap. Packages that do not use `alloc` must avoid them.
- **Give each `thread_local` variable its memory.** On Linux without libc, the startup code and
  `start_thread` copy the initial values and set the thread pointer. What runs before that must
  not use such variables, and its own variables must be `constinit`, or they are initialized once
  more afterwards. On macOS, `thread_local` variables cannot be aligned to more than 16 bytes.
- **Do not use `long double`.** On `aarch64` Linux every operation on it is a function call.

Two flags avoid further calls:

- `-fno-math-errno` lets `__builtin_sqrt` become one instruction. It is already the default
  on macOS.
- `-mno-outline-atomics`, on `aarch64` Linux only, keeps atomic operations inline. Clang may
  otherwise call helpers from libgcc, depending on what is installed.

## How `cxx` finds the compiler

`cxx` uses the first directory that has Clang 21 or later with `clang-scan-deps` (and, on
Linux, `ld.lld`) next to it:

1. the directory in the environment variable `CXX_LLVM`; if it is set, no other is tried
2. the directory of `clang++-23`, then of `clang++`, `clang++-22` and `clang++-21`, in `PATH`
3. the usual places for Homebrew and for the packages from apt.llvm.org

Ninja is taken from `PATH`. On macOS the SDK comes from `SDKROOT` or `xcrun`.
