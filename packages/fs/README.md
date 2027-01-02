# fs

Files, directories and paths.

```toml
[dependencies]
fs = "0.1"
```

```cpp
import fs;
import io;

int main() {
    auto manifest = fs::read_text("cxx.toml");
    if (!manifest) {
        io::eprintln("cannot read the manifest: {}", manifest.error());
        return 1;
    }
    io::println("{}", manifest->slice(0, 9));
    return 0;
}
```

```text
[package]
```

## Overview

| Group | Use it for |
|---|---|
| [Whole files](#whole-files) | `read_text`, `write_text`, `replace_text` |
| [`File`](#file) | Reading and writing piece by piece |
| [Files by name](#files-by-name) | `exists`, `metadata`, `copy_file`, `rename` |
| [Directories](#directories) | `list`, `make_directories`, `remove_tree` |
| [Temporary files](#temporary-files) | `TemporaryDirectory`, `TemporaryFile` |
| [Paths](#paths) | `join`, `parent`, `extension` |

- Paths are ordinary text with `/` between the parts. Relative ones start in the current directory.
- Functions that can fail return an `io::Result`, with the error from [`io`](../io/README.md#error).
- Functions follow symbolic links, unless this manual says otherwise.

## Whole files

| Call | Result |
|---|---|
| `read_text(path)` | A `String`. Fails with "invalid text" if the file is not UTF-8 |
| `read_bytes(path)` | A `Vec<u8>` |
| `write_text(path, text)`, `write_bytes(path, data)` | Creates the file, or replaces its contents |
| `replace_text(path, text)`, `replace_bytes(path, data)` | The same in one step: others see the old contents or the new ones, but never a part |

Use `replace_text` for files that must not be lost if the program is interrupted. It needs
permission to create files in the directory, and replaces a symbolic link by a file.

## `File`

An open file. The destructor closes it. It is an `io::Reader` and an `io::Writer`, so all their
functions work too, such as `print`, `write_text` and `read_text`.

| Open | |
|---|---|
| `File::open(path)` | For reading. The file must exist |
| `File::create(path)` | For writing. Creates it, or removes its old contents |
| `File::create_new(path)` | The same, but fails if the file exists |
| `File::open_append(path)` | For writing at the end. Creates it if necessary |
| `File::open_update(path)` | For reading and writing. The file must exist |

| Use | |
|---|---|
| `f.read(buffer)`, `f.write(data)` | Each call goes to the system |
| `f.seek(offset)`, `f.seek(offset, SeekFrom::end)` | Moves the place for both. Returns the distance from the start |
| `f.metadata()` | See [below](#files-by-name) |
| `f.set_size(size)` | Cuts the file, or adds zeros |
| `f.lock()` | Keeps other programs away that call this too, until the file is closed |
| `f.try_lock()` | The same without waiting: a `Result` with false if another one has the lock |
| `f.sync()` | Waits until the contents are on the disk |
| `f.close()` | Closes it now, and reports errors that the destructor must ignore |
| `f.handle()` | For functions of `sys` and `process`. Still belongs to the `File` |

`SeekFrom` is `start`, `current` or `end`. For many small pieces, use a buffer:

```cpp
import core;
import fs;
import io;
import text;

io::Result<int> count_lines(core::Str path) {
    auto file = fs::File::open(path);
    if (!file)
        return file.error();
    io::BufferedReader reader(*file);
    text::String line;
    for (int count = 0;; count++) {
        auto more = reader.read_line(line);
        if (!more)
            return more.error();
        if (!*more)
            return count;
    }
}
```

## Files by name

| Call | Result |
|---|---|
| `exists(path)`, `is_file(path)`, `is_directory(path)` | False also if the answer cannot be found out |
| `metadata(path)` | What the system knows about the file |
| `link_metadata(path)` | The same about a link itself |
| `copy_file(from, to)` | Copies the contents, and whether it is a program. Replaces `to` |
| `rename(from, to)` | Gives it another name on the same disk. Replaces `to` if it is a file |
| `remove_file(path)` | |
| `set_executable(path, executable)` | Allows or forbids to run the file |
| `make_link(target, path)` | Creates a symbolic link. `target` is relative to the directory of the link |
| `read_link(path)` | Where a link leads |
| `absolute_path(path)` | The path need not exist |
| `real_path(path)` | The absolute path without links, `.` and `..`. It must exist |

`Metadata` has a `kind` (`FileKind::file`, `directory`, `link` or `other`), `is_executable`, the
`size` in bytes, and the time `modified` as a [`time::Timestamp`](../time/README.md#timestamp).

## Directories

| Call | Result |
|---|---|
| `list(directory)` | Everything in it, sorted by name |
| `list_tree(directory)` | Also everything below. The names are relative to `directory` |
| `make_directory(path)` | Fails if it exists, or if the directory above is missing |
| `make_directories(path)` | Also creates those above. Succeeds if it exists |
| `remove_directory(path)` | It must be empty |
| `remove_tree(path)` | Removes it **with everything in it**. Succeeds if there is nothing |

The lists are a `Vec<Entry>`. Each `Entry` has a `name` and a `kind`. `list_tree` and `remove_tree`
do not follow symbolic links.

```cpp
import fs;
import io;

int main() {
    auto work = fs::TemporaryDirectory::create();
    if (!work || !fs::make_directories(work->join("a/b")) ||
        !fs::write_text(work->join("a/c.txt"), "hello"))
        return 1;
    for (const fs::Entry& entry : *fs::list_tree(work->path()))
        io::println("{}{}", entry.name, entry.kind == fs::FileKind::directory ? '/' : ' ');
    return 0;
}
```

```text
a/
a/b/
a/c.txt
```

## Temporary files

They disappear when the object is destroyed.

| `TemporaryDirectory` | |
|---|---|
| `TemporaryDirectory::create()` | In the directory for temporary files |
| `TemporaryDirectory::create_in(directory)` | |
| `d.path()`, `d.join(name)` | Its path, and that of something in it |
| `d.keep()` | Keeps the directory, and returns its path |

| `TemporaryFile` | |
|---|---|
| `TemporaryFile::create()`, `TemporaryFile::create_in(directory)` | |
| `t.file()`, `t.path()` | The open `File`, and its path |
| `t.keep_as(path)` | Gives the file its final name on the same disk, and keeps it |

## Paths

These only work with the text, and do not look at the disk.

| Call | Result |
|---|---|
| `join("a", "b")` | `a/b`. If the second path is absolute, just that one |
| `parent("a/b")` | An `Option` with `a`. For `a` it is `.`, and for `/` nothing |
| `file_name("a/b.txt")` | `b.txt` |
| `stem("a/b.tar.gz")` | `b.tar` |
| `extension("a/b.tar.gz")` | An `Option` with `gz` |
| `is_absolute(path)` | Whether it starts with `/` |
| `normalize("a/./b/../c")` | `a/c` |
| `relative_path("/a/b", "/a/c/d")` | `../c/d`: how to get from one directory to another place |

`normalize` and `relative_path` do not know about symbolic links. `real_path` does.

## See also

- [`io`](../io/README.md): buffers and errors
- [`env`](../env/README.md): the current directory
