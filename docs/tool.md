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
- A problem that does not stop the command starts with `warning: ` instead.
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

- The library files of a [workspace](repository.md#workspaces) member are compiled only once, for
  everybody who uses it: see [below](#shared-results).
- The profile is `debug` or `release`; for tests and examples `test` or `example`, with
  `-release` added for `--release`. For `cxx check` it is `check`: this has only the compiled
  modules, and an empty `.o` for each other file without errors. With `--sanitize`, the names of the
  [sanitizers](sanitizers.md) follow.
- `.lock` keeps two builds from using the same directory at once. The second one waits, and says so.
  `cxx clean` waits too. Programs run without the lock.
- The hash covers the source file, the compiler version, all flags, and the hashes of the
  imported modules. Ninja compiles a file when no result with that name exists.
- Editing an implementation file compiles only that file. Editing a module interface or a
  partition also compiles everything that imports it, directly or not, even if only a
  comment changed. Put code that changes often into implementation files.
- A successful build removes results that it does not use, except shared ones.
- Only files whose contents changed are scanned again.
- The compiler gets its arguments in a file, `<result>.rsp`, because Ninja shows the whole command after
  an error. The file stays in that case, so the command that is shown can be run again.

### Shared results

The results for the library of a workspace member are in the directory of the member, and not in
that of the project: in `<member>/build/<profile>/obj/<member>/`, where `cxx build` in the member
has them too. All projects with this member use the same files, and so do its own tests and
examples. The code is in `shared.cpp`.

- The profile is `debug` or `release`, also for tests and examples. Sanitizers have their own
  directories. `cxx check` shares nothing.
- The results must be the same in all projects. So these files have absolute paths, and only get the
  options for the packages that they import. In panics they are called `core/src/option.cppm`. A
  member that imports something from outside the workspace is not shared.
- `<file>-<hash>.done` says that the results are complete, and its time says when they were used.
  Then `build.ninja` has no rule for the file. Results without it may come from a build that was
  interrupted, so the next one removes them and compiles the file again.
- A build that misses something locks the directories where it is, always in the order of their
  paths. If everything is there, it locks nothing.
- What nobody has used for 30 days is removed when something is compiled there.
- If the directory of a member cannot be written, its results go into the project.
- `CXX_SHARED=0` turns this off, so that a build compiles everything itself.
- Do not run `cxx clean` in a member while a project with it is built.

## Code

The tool is a package like any other, called `cxx`. Everything except `src/main.cpp` is in its
library, so that the tests can use it. `tool/workspace.toml` connects it with the packages in
`packages/`, so it is always built with the library of the same commit.

- [style.md](style.md) applies here too, except that `Error` can be copied.
- A function that can fail returns `Result<T>`. Check it and pass the error on.
- Files and other programs are used through the partition `os`, which adds to the errors what the
  user should read.
- If the library lacks something, add it there and not here.
- Tests must not change the real `~/.cxx`.

## Editors

Each build writes `build/compile_commands.json`, in `database.cpp`. All kinds of builds share it:
files that are not in a build, such as the tests in `cxx build`, keep their entries. After a build
that has failed, a file keeps its old entry if a module that it needs could not be compiled, because
the old results are still there. So an editor works best when it is needed most.

## Bootstrap

The tool needs itself to be built. `tool/bootstrap/bootstrap.sh` solves this on a new machine, in
two stages and about 10 seconds. Each stage compiles everything itself, with `CXX_SHARED=0`. The
files named below are in `tool/bootstrap/`.

| Stage | What | Built by |
|---|---|---|
| 1 | The tool, in `tool/build/bootstrap/` | Ninja, with the list of files in `bootstrap.ninja` |
| 2 | The tool, which becomes `tool/build/cxx` | stage 1 |

Stage 2 differs from stage 1, because the tool builds programs in another way than
`bootstrap.ninja`. But from there on nothing may change: `bootstrap.sh check` also builds stage 3
with stage 2, here and in a copy of the sources in another directory. All three programs must be
identical, byte for byte.

`bootstrap.ninja` names every source file of the tool and of the packages it uses, and what each
one imports. Files for one system are in `bootstrap.macos.ninja` and `bootstrap.linux.ninja`.
Do not edit them: after adding, removing or renaming a source file, or changing its imports, run
`update-bootstrap.sh`, which needs a working `tool/build/cxx`. `bootstrap.sh check` fails if they
are out of date.

- The compiler flags are in `bootstrap.sh`. If the tool or the library needs a new one, add it
  there and in `tool/src/toolchain.cpp`.
- The list has no flags for single files, so the tool and the packages it uses cannot have
  features.

To work on the tool, run `build/cxx build` and `build/cxx test` in `tool/`. The result is
`build/debug/cxx`; set `CXX_TOOL` to its absolute path to run the end-to-end tests with it. Keep a
working `build/cxx` until the new one passes them.

## Releases

Everybody can download the finished tool from
[GitHub](https://github.com/sergev/cxx/releases). Its version is the one in `tool/cxx.toml`, and has
nothing to do with those of the library.

1. Set the new version in `tool/cxx.toml` and `tool/src/options.cppm`, and describe it in
   [changes.md](changes.md). Commit and push, and wait until CI has passed.
2. Set the tag and push it: `git tag cxx-0.2.0 && git push origin cxx-0.2.0`.
3. `.github/workflows/release.yml` compares the tag with `cxx.toml`, runs all tests once more, and
   makes the release with the programs that have passed them, and the file `SHA256SUMS`. Then it
   follows [start.md](start.md) with them.

`tool/make-archive.py` makes the archives. It also checks that a program runs on other computers: on
macOS 14.4 or later with only the library of the system, and on Linux without any library.
`bootstrap.sh` sets `MACOSX_DEPLOYMENT_TARGET` for this. CI makes the archives after every test and
keeps them for a week, so that a mistake is found before a release.

The names come from `uname`, so that one command finds the right archive on all systems. They have
no version, so that the address of the newest release stays the same.

## Tests

`packages/test.sh` runs `cxx test` in all packages, including `tool/` and the programs in
`examples/`. `tool/tests/e2e.sh` runs the finished program in temporary directories. It needs Python for a small web server, and pandoc.
`packages/manuals.py` checks the manuals and runs their examples; see [style.md](style.md#manuals).
`tool/tests/start.py` does what [start.md](start.md) says, and compares the output. It needs the web.
CI runs it twice: with the new tool, and on empty machines with the released one. So do not describe
there what is not released yet.
`packages/tls/tests/interop.py` tests TLS with OpenSSL, and with a server in Python that breaks the
rules; `server_interop.py` does the same for our server; `packages/http/tests/interop.py` tests HTTP with TLS, proxies and other methods than GET. The
certificates and test vectors of `crypto` and `x509` are made by scripts in their `tests/`,
which only run when something in them changes.
