# env

What a program gets from whoever starts it: arguments, environment variables and the current
directory.

```toml
[dependencies]
env = "0.1"
```

```cpp
import core;
import env;
import io;

int main() {
    for (core::Str argument : env::arguments())
        io::println("argument: {}", argument);
    io::println("{} arguments", env::arguments().size());
    io::println("editor: {}", env::variable("NO_SUCH_VARIABLE").value_or("vi"));
}
```

```text
0 arguments
editor: vi
```

## Arguments

`arguments()` returns an `Arguments`. The name of the program is not among them.

| Call | Result |
|---|---|
| `for (Str a : arguments())` | All arguments |
| `arguments().size()`, `arguments().is_empty()` | |
| `arguments()[index]` | One of them. Panics if the index is out of range |
| `program_name()` | The name under which the program was started. Not always where its file is |

For options such as `--quiet`, use [`cli`](../cli/README.md).

## Variables

| Call | Result |
|---|---|
| `variable(name)` | An `Option` with the value, which may be empty |
| `variables()` | All, for a range-for. The type is `Variables` |
| `home_directory()` | An `Option` with the user's own directory, from `HOME` |
| `temporary_directory()` | Where temporary files belong: `TMPDIR`, or else `/tmp` |

Each `Variable` has a `name` and a `value`:

```cpp
int count = 0;
for (env::Variable v : env::variables())
    count += !v.name.is_empty();
```

A program cannot change its own environment, because other threads may be reading it.
[`process`](../process/README.md) sets variables for the programs that it starts.

The system does not promise that arguments and variables are UTF-8. They are passed on as they are.
If it matters, check them with `text::String::from_utf8`.

## The system

| Name | |
|---|---|
| `current_directory()` | Where relative paths start, as a `sys::Result<String>`. Fails if it was removed |
| `system` | `System::macos` or `System::linux` |
| `processor` | `Processor::arm64` or `Processor::x86_64` |

Both of the last are constants: the system and the processor that the program was compiled for.

```cpp
if constexpr (env::system == env::System::macos)
    io::println("a Mac");
```

## See also

- [`fs`](../fs/README.md): `absolute_path`
- [`process`](../process/README.md): starting other programs
