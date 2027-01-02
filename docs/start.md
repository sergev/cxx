# First steps

From an empty machine to a program with a dependency and a test. You should know some C++, and how
to use a terminal.

## Install Clang and Ninja

`cxx` uses the compiler Clang, version 21 or later, and the build tool Ninja.

### macOS

You need macOS 14.4 or later on a Mac with Apple silicon, and [Homebrew](https://brew.sh), which
also installs the Command Line Tools of Apple. Apple's own Clang is not enough.

```sh
brew install llvm ninja
```

### Debian

```sh
sudo apt-get update
sudo apt-get install -y wget curl gnupg lsb-release
wget https://apt.llvm.org/llvm.sh
sudo bash llvm.sh 23
sudo apt-get install -y clang-tools-23 ninja-build
```

### Ubuntu

```sh
sudo apt-get update
sudo apt-get install -y wget curl gnupg lsb-release software-properties-common
wget https://apt.llvm.org/llvm.sh
sudo bash llvm.sh 23
sudo apt-get install -y clang-tools-23 ninja-build
```

[toolchain.md](toolchain.md#installing) has more about this. On other systems with Linux, install
Clang with `clang-scan-deps`, LLD and Ninja from their packages.

## Install `cxx`

`cxx` is a single file. This puts it into `~/.local/bin`:

```sh
mkdir -p ~/.local/bin
curl -fL https://github.com/sergev/cxx/releases/latest/download/cxx-$(uname -s)-$(uname -m).tar.gz |
    tar -xz -C ~/.local/bin cxx
export PATH="$HOME/.local/bin:$PATH"
```

The last line is only for this terminal. Add it to `~/.zshrc` on macOS or `~/.bashrc` on Linux,
unless the directory is in your `PATH` already. Now this should work:

```sh
cxx --version
```

## Create a program

```sh
cxx new words
cd words
cxx run
```

```text
Created program 'words'
Hello, world!
```

The first time, `cxx` also downloads the packages that the program needs. They are kept in `~/.cxx`.
The new directory has these files:

| File | Contents |
|---|---|
| `cxx.toml` | The name of the package, and what it depends on |
| `src/main.cpp` | The program |
| `cxx.lock` | The exact versions of all dependencies. Commit it, but do not edit it |
| `build/` | Results. You can delete it at any time |

This is the program:

```cpp
import io;

int main() {
    io::println("Hello, world!");
}
```

There is no `#include` and no `std::`. `cxx` has a standard library of its own, which consists of
packages. `io` is one of them: `import io;` makes its names available, and they all start with
`io::`.

## Use another package

The program shall count words. For this it needs the arguments of the command line, which are in
the package `env`. Change `src/main.cpp`:

```cpp src/main.cpp
import env;
import io;

int main() {
    for (auto argument : env::arguments())
        io::println("{}", argument);
}
```

```sh fails
cxx run
```

```text
src/main.cpp:1: error: module 'env' is imported, but is not in [dependencies]
note: add 'env' to '/home/ann/words/cxx.toml'
```

A program can only use packages that are in its `cxx.toml`. This adds one, in the newest version:

```sh
cxx add env
```

Look at `cxx.toml`: the package is now in the section `[dependencies]`. You can also edit this file
yourself.

What follows `--` are the arguments of your program:

```sh
cxx run -- one two
```

```text
one
two
```

The version in `cxx.toml` is the lowest one that your program accepts. Later, `cxx update` asks for
newer ones. The [website](https://cxxpkgs.github.io) has all packages with their manuals.

## Count the words

Tests cannot use what is in `main.cpp`. So put the function into `src/lib.cppm`, a module with the
name of the package. It needs three more packages:

```sh
cxx add collections core text
```

```cpp src/lib.cppm
export module words;

import collections;
import core;
import text;

export namespace words {

// How often each word is in the text. The result refers to the text, which must live longer.
collections::Map<core::Str, int> count(core::Str text) {
    collections::Map<core::Str, int> counts;
    for (auto word : text::split(text, " "))
        counts.find_or_insert(word)++;
    return counts;
}

}
```

`core::Str` is a view of a text that is somewhere else. `Map` is a hash table, and `find_or_insert`
gives the value for a key, which is 0 for a new one. Now `src/main.cpp` can import the module:

```cpp src/main.cpp
import env;
import io;
import words;

int main() {
    if (env::arguments().size() != 1) {
        io::eprintln("usage: words <text>");
        return 1;
    }
    for (auto [word, count] : words::count(env::arguments()[0]))
        io::println("{} {}", word, count);
}
```

```sh
cxx run -- "the cat and the dog"
```

```text
the 2
cat 1
and 1
dog 1
```

## Write a test

Tests are in `tests/`, and use the package `test`. Only they need it, which `--dev` says:

```sh
cxx add --dev test
```

What happens if there are two spaces between words? Write `tests/count.cpp` to find out:

```cpp tests/count.cpp
import test;
import words;

static test::Case repeated{"counts a word that is there twice", [] {
    auto counts = words::count("the cat and the dog");
    test::equal(counts.size(), 4u);
    test::equal(*counts.find("the"), 2);
}};

static test::Case spaces{"ignores additional spaces", [] {
    test::equal(words::count("a  b ").size(), 2u);
}};
```

```sh fails
cxx test
```

```text
tests/count.cpp:11: the values are not equal
    left:  3
    right: 2
FAILED ignores additional spaces
1 passed, 1 failed
```

The empty text between the two spaces was counted as a word, and the one at the end too. Correct the
function in `src/lib.cppm`:

```cpp src/lib.cppm function
collections::Map<core::Str, int> count(core::Str text) {
    collections::Map<core::Str, int> counts;
    for (auto word : text::split(text, " ")) {
        if (!word.is_empty())
            counts.find_or_insert(word)++;
    }
    return counts;
}
```

```sh
cxx test
```

```text
2 passed, 0 failed
```

## Build it for others

So far, the program was built for finding mistakes. `--release` makes it small and fast:

```sh
cxx build --release
./build/release/words "to be or not to be"
```

```text
to 2
be 2
or 1
not 1
```

This file is all that the program needs. You can copy it to another computer with the same system
and processor. On macOS, its version must not be older than yours.

## How to go on

- [The website](https://cxxpkgs.github.io) has the manuals of all packages. Begin with
  [core](https://cxxpkgs.github.io/manual/core/index.html),
  [text](https://cxxpkgs.github.io/manual/text/index.html) and
  [collections](https://cxxpkgs.github.io/manual/collections/index.html).
- [Three complete programs](../examples/README.md) show how larger projects can look.
- [The README](../README.md) explains what `cxx` can do, and why the library is as it is.
- [manifest.md](manifest.md) describes everything that `cxx.toml` can contain.
- [editors.md](editors.md) says how your editor can show errors and complete names.
- `cxx check` finds errors faster than a build, and `cxx --help` lists all commands.
- Something does not work, or this text is not clear? Please
  [tell us](https://github.com/sergev/cxx/issues).
