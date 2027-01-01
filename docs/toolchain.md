# Toolchain

What `cxx` needs from the compiler, and how it uses it. Everything here was tried with
Clang 23.1.8 unless it says otherwise.

## Required versions

| Tool | Minimum |
|---|---|
| Clang, with `clang-scan-deps` | 23 |
| LLD (Linux only) | same as Clang |
| Ninja | 1.11 |

Clang 23 is the oldest version tested, not the oldest that could work. Raise the minimum
deliberately, and never above what the package managers below provide.

The library relies on these C++23 features, all of which Clang 23 supports: deducing
`this`, `if consteval`, temporaries that live for the whole range-`for` loop, static
`operator()`, `operator[]` with several arguments, and `[[assume]]`.

Supported targets are `arm64` on macOS, and `aarch64` and `x86_64` on Linux.

## Installing

**macOS.** Apple's Clang has no `clang-scan-deps`, so install LLVM from Homebrew:

```
brew install llvm ninja
```

Homebrew does not put LLVM on `PATH`. The tools are in `$(brew --prefix llvm)/bin`.
The Command Line Tools (`xcode-select --install`) are also needed, for the SDK.

**Debian and Ubuntu.** Use the packages from [apt.llvm.org](https://apt.llvm.org):

```
wget https://apt.llvm.org/llvm.sh
sudo bash llvm.sh 23
sudo apt install clang-tools-23 ninja-build
```

`clang-scan-deps` is in `clang-tools-23`. The programs have a version suffix, such as
`clang++-23`. These steps have not been tried yet.
