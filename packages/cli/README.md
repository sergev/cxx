# cli

Options, arguments and commands of a program, with help text.

```toml
[dependencies]
cli = "0.1"
```

```cpp
import core;
import cli;
import collections;
import io;
import text;

int main() {
    bool quiet = false;
    core::u32 threads = 4;
    collections::Vec<text::String> files;

    cli::Parser parser("pack", "Compresses files.");
    parser.flag("-q, --quiet", quiet, "Show only errors");
    parser.option("-j, --threads <n>", threads, "How many files at once");
    parser.argument("[<file>...]", files, "What to compress");
    if (auto status = parser.run())
        return *status;

    io::println("{} files with {} threads", files.size(), threads);
}
```

```text
0 files with 4 threads
```

Options are declared as the help text shows them. This is what `pack --help` prints:

```text
Compresses files.

Usage: pack [options] [<file>...]

Arguments:
  <file>  What to compress

Options:
  -q, --quiet        Show only errors
  -j, --threads <n>  How many files at once (normally 4)
  -h, --help         Show this text
```

## Overview

| Name | What it is |
|---|---|
| [`Parser`](#parser) | Describes a command line, and reads it |
| [`between`, `choice`](#values-with-limits) | Values with limits |
| [`Error`](#errors) | What is wrong with a command line |

What users can write:

- `--threads 4`, `--threads=4`, `-j 4` or `-j4`. If an option comes again, the last one counts.
- Several letters together: `-rn` is `-r -n`.
- Options before, between and after the arguments.
- `--`, after which nothing is an option. `-` alone never is one, and neither is a number such as
  `-5`, unless there are options with digits.

## `Parser`

| Declare | |
|---|---|
| `Parser(name, description)` | The name of the program, and a sentence about it |
| `p.flag("-q, --quiet", target, help)` | An option without a value. Either name can be missing |
| `p.option("-j, --threads <n>", target, help)` | An option with a value |
| `p.argument("<file>", target, help)` | An argument that must be there |
| `p.argument("[<file>]", target, help)` | One that can be missing |
| `p.argument("<file>...", target, help)` | One or more, as the last ones. `"[<file>...]"` also allows none |
| `p.command(name, description)` | A [command](#commands), which is a `Parser` too |
| `p.version("1.0")` | Adds `-V` and `--version` |
| `p.notes(text)` | Something for the end of the help text |

These panic if a name is used twice or has a wrong form. `-h` and `--help` always exist, unless the
program uses these names for something else.

| Read | |
|---|---|
| `p.run()` | Reads the arguments of the program. Returns an `Option` with the exit status if the program should end now: 0 after the help text or the version, 2 after an error, which it prints |
| `p.parse(arguments)` | Only reads, and returns a `Result` with an `Outcome`: `ready`, `help` or `version` |
| `p.is_chosen()` | For a command: whether the user has chosen it |
| `p.help(width)` | The help text. Lines have at most 80 characters without the argument |

### Targets

The target is a variable, which must live as long as the `Parser` is used. Its value from before is
the standard, which the help text shows.

| Target of an option or argument | |
|---|---|
| A number | Must fit into its type |
| `text::String` | |
| `core::Str` | Only if the arguments live long enough. With `run` they always do |
| A type with a function `parse`, such as `time::Date` or `net::SocketAddress` | |
| An `Option` of these | To find out whether it was there |
| A `Vec` of these | Gets one more value each time |
| `between(...)`, `choice(...)` | See below |
| A function with a `Str` | Returns `core::Result<void, text::String>`. The error says what is wrong with the value |

| Target of a flag | |
|---|---|
| A `bool` | Becomes `true` |
| An integer | Counts how often the flag is there, as in `-vv` |
| A function without parameters | |

Functions are called in the order of the command line, so an option can change what the arguments
after it mean:

```cpp
text::String folder(".");
collections::Vec<text::String> paths;
cli::Parser parser("show");
parser.option("-d <folder>", folder, "Where the next files are");
parser.argument("<file>...", [&](core::Str file) -> core::Result<void, text::String> {
    if (text::contains(file, "/"))
        return text::String("not a name");
    paths.push(text::concat(folder, "/", file));
    return {};
});
const core::Str arguments[] = {"a", "-d", "src", "b", "c"};
if (parser.parse(arguments))
    io::println("{}", paths);
```

```text
[./a, src/b, src/c]
```

### Values with limits

| Call | Accepts |
|---|---|
| `between(target, least, most)` | Only numbers in this range. The type is `Between<T>` |
| `choice(target, {{name, value}, ...})` | Only these names. The type is `Choices<T>`, whose `choices` are each a `Choice<T>` |

The values of a `choice` can have any type with `==`:

```cpp
core::u32 threads = 4;
core::Option<bool> color;
cli::Parser parser("show");
parser.option("-j <n>", cli::between(threads, 1, 100), "How many files at once");
parser.option("--color <when>",
              cli::choice(color, {{"always", true}, {"never", false}, {"auto", core::none}}),
              "When to use colors");
const core::Str arguments[] = {"--color=sometimes"};
io::println("{}", parser.parse(arguments).error());
```

```text
wrong value 'sometimes' for '--color': not always, never or auto
```

### Commands

A command has its own options and arguments, and can have commands itself. The options of the
program are possible before and after it:

```cpp
bool quiet = false, release = false;
cli::Parser parser("make");
parser.flag("-q, --quiet", quiet, "Show only errors");
auto& build = parser.command("build", "Compile everything");
build.flag("--release", release, "Optimize");
parser.command("clean", "Remove the results");

const core::Str arguments[] = {"build", "--release", "-q"};
if (parser.parse(arguments) && build.is_chosen())
    io::println("build, {}", release ? core::Str("optimized") : core::Str("for debugging"));
```

```text
build, optimized
```

- `make build --help` describes this command.
- One of the commands must be there. Without any arguments at all, the user gets the help text.
- A `Parser` has commands or arguments, but not both.

## Errors

`parse` returns a `Result<T>`, which is `core::Result<T, cli::Error>`. An `Error` has a `kind`, a
`description`, a `message()` and `clone()`. After an error, some variables have changed.

| `ErrorKind` | |
|---|---|
| `unknown_option`, `unknown_command` | The message suggests a similar name, if there is one |
| `missing_value`, `unexpected_value` | An option needs a value, or takes none |
| `invalid_value` | Of an option or an argument |
| `missing_argument`, `unexpected_argument` | There are not enough, or too many |
| `missing_command` | |

Conditions between options, such as "either `-a` or `-b`", are left to the program.

## See also

- [`env`](../env/README.md): the arguments as they are, and environment variables
