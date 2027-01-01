# The `cxx` tool: conventions

For people who work on the tool itself. The commands are described in the
[README](../README.md).

## Messages

Errors go to standard error, in the same format as compilers use, so that editors can
find the place:

```
cxx.toml:7: error: unknown key 'licence' in [package]
```

- The file is relative to the current directory, unless the absolute path is shorter. The
  line, or the file and the line, are left out when they do not apply.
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
is 1. `cxx test` returns 1 if a test fails, or if no test matches the filter.

## The `build` directory

| Path in the main package | Contents |
|---|---|
| `build/<profile>/<name>` | The program, the example, or `<name>-tests` |
| `build/<profile>/build.ninja` | Instructions for Ninja, written by every build |
| `build/<profile>/obj/<package>/<file>-<hash>` | Object file (`.o`) and compiled module (`.pcm`) |
| `build/<profile>/scan.json` | Modules provided and imported by each source file |

- The profile is `debug` or `release`; for tests and examples `test` or `example`, with
  `-release` added for `--release`.
- The hash covers the source file, the compiler version, all flags, and the hashes of the
  imported modules. Ninja compiles a file when no result with that name exists.
- Editing an implementation file compiles only that file. Editing a module interface or a
  partition also compiles everything that imports it, directly or not, even if only a
  comment changed. Put code that changes often into implementation files.
- A successful build removes results that it does not use.
- Only files whose contents changed are scanned again.

## Code

- The tool must compile with any C++23 compiler, without exceptions or RTTI.
- A function that can fail returns `Result<T>`. Check it and pass the error on.
- Only `os.cpp` may use system headers.
- Tests must not touch the real `~/.cxx`. They set `CXX_HOME` to a temporary directory.

## Tests

`tool/bootstrap.sh test` builds the tool and runs the unit tests in `tool/tests/`.
`tool/tests/e2e.sh` runs the finished program in temporary directories. `packages/test.sh`
runs `cxx test` in all library packages.
