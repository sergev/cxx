# Examples

Four small but complete programs, written with the library of this repository. They show how the
packages work together, and how a project with several files and tests can look.

| Program | What it does | Look here for |
|---|---|---|
| [`search`](#search) | Finds lines in files, as `grep` does | `regex`, a pool of threads, colors on a terminal |
| [`fetch`](#fetch) | Downloads several files at once, and checks them | `http`, a channel between threads, temporary files, retries, a display of progress, Ctrl-C |
| [`store`](#store) | A server that keeps values for other programs | `net`, a thread for each client, values that many threads read, data that survive a restart |
| [`site`](#site) | A web server for the files of a directory | `http::Server`, paths from strangers, HTML |

Small examples for a single package are in `packages/<name>/examples/`.

## Building them

First [build `cxx`](../README.md#getting-started). Then, in the directory of a program:

```
cd examples/search
../../tool/build/cxx test                      # its tests
../../tool/build/cxx run -- --help             # arguments for the program follow after --
../../tool/build/cxx build --release           # makes build/release/search
```

The file [`workspace.toml`](workspace.toml) lets them use the packages in `packages/`, as they are
here. For a project of your own, copy one of the directories to another place. There, `cxx`
downloads the published packages instead. This will work after the next release: `cli` and `regex`
are not published yet, nor are the pool of threads, the
signals and the web server.

`packages/test.sh` tests these programs too.

All of them describe their options with [`cli`](../packages/cli/README.md), which also makes the
text for `--help`.

## search

```
search [options] <pattern> [<path>...]
```

```
$ build/release/search -n 'StringWriter\b' ../../packages/io/src/stream.cppm
117:class StringWriter : public Writer {
119:    explicit StringWriter(String& string) : string_(string) {}
```

- The pattern is one of the package [`regex`](../packages/regex/README.md). So no pattern can make the
  program hang.
- `files` searches directories, several files at a time, and still prints the results in order. It
  leaves out files that are not text.
- The exit status is 0 if something was found, 1 if not, and 2 after an error.

## fetch

```
fetch [options] <address>...
```

```
$ build/release/fetch -d downloads https://cxxpkgs.github.io/index/io.toml https://cxxpkgs.github.io/index/fs.toml
downloads/io.toml  421 bytes
downloads/fs.toml  589 bytes
2 files, 1.0 KB, in 0.1 s
```

- `-s` compares a file with a SHA-256, and `-i` reads a list of addresses, checksums and names.
- A file appears under its name only when it is complete and right. Until then it is a temporary
  file.
- It tries again if the server has a problem, but not if the file does not exist.
- After Ctrl-C it removes its temporary files, and tells how many files are missing. A second Ctrl-C
  ends it at once.

## store

```
store [options]
```

One request and one answer for each line, so that `nc` is enough to try it:

```
$ build/release/store --file values &
listening at 127.0.0.1:7070
$ printf 'SET color dark blue\nGET color\nADD visits 5\nADD visits 1\nQUIT\n' | nc 127.0.0.1 7070
OK
= dark blue
= 5
= 6
$ printf 'SHUTDOWN\n' | nc 127.0.0.1 7070
OK
```

- [`src/lib.cppm`](store/src/lib.cppm) lists all requests.
- `SHUTDOWN`, Ctrl-C and `kill` let it finish the present requests first.
- With `--file`, each change is written to a file before the answer. After a restart, the values are
  there again. The file is made shorter when most of it is out of date.
- **There is no password and no encryption.** So it listens only to programs on the same computer,
  unless `--listen` says something else.

## site

```
site [options] [<directory>]
```

```
$ build/release/site ../..
http://127.0.0.1:8000/
127.0.0.1 GET / 200
127.0.0.1 GET /README.md 200
```

- Shows `index.html` if a directory has one, and otherwise a list of the files.
- What starts with a dot, such as `.git`, is never sent. Nor is a file outside of the directory to
  which a symbolic link leads.
- **Everybody who can connect can read all files.** So it listens only to programs on the same
  computer, unless `--listen` says something else.
- With `--certificate` and `--key` it uses `https://`. After `kill -HUP` it reads both files again,
  because certificates expire.

## Where they come from

The first three were written to find out what the library was still missing;
[docs/findings.md](../docs/findings.md) has the list. The packages `cli` and `regex`, and the
pool of threads, have replaced code that was in these programs at first.
