# The `cxx` tool: conventions

For people who work on the tool itself. The commands are described in the
[README](../README.md).

## Messages

Errors go to standard error, in the same format as compilers use, so that editors can
find the place:

```
cxx.toml:7: error: unknown key 'licence' in [package]
```

- The file is relative to the current directory when it is inside it. The line, or the
  file and the line, are left out when they do not apply.
- A message starts in lower case, has no full stop, and quotes names with `'...'`.
- Advice on what to do goes on a second line that starts with `note: `.
- `cxx` stops at the first error. Errors from the compiler are shown unchanged.

## Exit status

| Status | Meaning |
|---|---|
| 0 | Success |
| 1 | The command failed, for example because of a compile error |
| 2 | The command line is wrong |

`cxx run` returns the status of the program. If the program cannot be built, the status
is 1.

## Code

- The tool must compile with any C++23 compiler, without exceptions or RTTI.
- A function that can fail returns `Result<T>`. Check it and pass the error on.
- Only `os.cpp` may use system headers.

## Tests

`tool/bootstrap.sh test` builds the tool and runs the unit tests in `tool/tests/`.
`tool/tests/e2e.sh` runs the finished program in temporary directories.
