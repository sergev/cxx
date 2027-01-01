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

The tool is a package like any other, called `cxx`. Everything except `src/main.cpp` is in its
library, so that the tests can use it. `tool/workspace.toml` connects it with the packages in
`packages/` and `extra/`, so it is always built with the library of the same commit.

- [style.md](style.md) applies here too, except that `Error` can be copied.
- A function that can fail returns `Result<T>`. Check it and pass the error on.
- Files and other programs are used through the partition `os`, which adds to the errors what the
  user should read.
- If the library lacks something, add it there and not here.
- Tests must not change the real `~/.cxx`.

## Bootstrap

The tool needs itself to be built. `tool/bootstrap.sh` solves this on a new machine, in three
stages and about 15 seconds:

| Stage | What | Built by |
|---|---|---|
| 0 | An older version that uses the C++ library of the system, in `tool/stage0/` | any C++23 compiler, from `CXX` or `c++` |
| 1 | The present tool | stage 0 |
| 2 | The present tool, which becomes `tool/build/cxx` | stage 1 |

Stage 2 can differ from stage 1, because the tool may build programs in another way than stage 0.
But from there on nothing may change: `tool/bootstrap.sh check` also builds stage 3 with stage 2,
here and in a copy of the sources in another directory. All three programs must be identical, byte
for byte.

[tool/stage0/README.md](../tool/stage0/README.md) says what stage 0 must be able to do.

To work on the tool, run `build/cxx build` and `build/cxx test` in `tool/`. The result is
`build/debug/cxx`; set `CXX_TOOL` to its absolute path to run the end-to-end tests with it. Keep a
working `build/cxx` until the new one passes them.

## Tests

`packages/test.sh` runs `cxx test` in all packages, including `tool/`. `tool/tests/e2e.sh` runs the
finished program in temporary directories.
