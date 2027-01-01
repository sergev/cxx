# The manifest, `cxx.toml`

Every package has a file `cxx.toml` in its top directory. `cxx` rejects unknown sections
and keys, so a spelling mistake is never ignored.

Sections marked *later* are checked, but a package that uses them cannot be built yet.

## Syntax

The file uses a subset of [TOML](https://toml.io): tables, inline tables, arrays, strings
on one line, integers and booleans. Dates, fractions, strings of several lines and names
with dots (`a.b = 1`) are not accepted.

## `[package]`

| Key | Required | Contents |
|---|---|---|
| `name` | yes | Name of the package, its module and its namespace |
| `version` | yes | Version, such as `"0.1.0"` |
| `description` | no | One line of text |
| `license` | no | [SPDX](https://spdx.org/licenses/) expression, such as `"MIT"` |

A **name** consists of lowercase letters, digits and underscores, and starts with a
letter. Since it is used in C++, these names are not allowed:

- C++ keywords, and `import`, `module`, `final`, `override` and `main`
- names with two underscores in a row, which are reserved for the compiler
- `std`, also when followed by digits, which is reserved for the C++ standard

A **version** has exactly three numbers. Additions such as `-beta` are not supported.

## `[dependencies]`

Each key is the name of a package. The value says where it comes from:

```toml
[dependencies]
text = { path = "../text" }                     # a local directory
core = "0.1"                                    # the repository (later)
color = { git = "https://example.com/color.git", tag = "v0.3.0" }       # later
```

- `path` is relative to the directory of this manifest. The package found there must have
  the same name as the key, and must be a library.
- A version has one, two or three numbers and means "this or any later compatible
  version".
- `git` needs a `tag`.

A source file may import only the packages listed here. Packages used by a dependency are
not included.

## Other sections

| Section | Contents |
|---|---|
| `[dev-dependencies]` | Like `[dependencies]`, for tests and examples only. They may depend on this package |
| `[features]` *later* | Each key is a feature, each value an array of other features it enables |
| `[target.macos.dependencies]`, `[target.linux.dependencies]` *later* | Dependencies for one system |
| `[profile.debug]`, `[profile.release]` *later* | `opt-level`, from 0 to 3, and `debug`, true or false |

## Source files

| File | Contents |
|---|---|
| `src/lib.cppm` | `export module <name>;`, the interface of the library |
| `src/main.cpp` | `main()` of the program. It belongs to no module |
| other `src/**/*.cppm` | A partition: `export module <name>:<part>;` or `module <name>:<part>;` |
| other `src/**/*.cpp` | Implementation: `module <name>;` |
| `tests/**/*.cpp` | Tests. They belong to no module, and may import the package itself |

- There must be a `src/lib.cppm`, a `src/main.cpp` or both.
- Partitions and implementation files need a `src/lib.cppm`. Without one there is no
  module for them to belong to.
- Files with other extensions, and hidden files, are ignored.
- A file called `*.macos.cpp`, `*.macos.cppm`, `*.linux.cpp` or `*.linux.cppm` is compiled
  only on that system, and ignored on the other. Two such files may define the same
  partition. Differences between processors are handled inside a file with `#if`.

## Linking

On macOS a program is linked only with `libSystem`. On Linux it is linked with no library
at all if the package `sys` is among its dependencies, directly or not, since `sys` contains
the startup code. Without `sys`, a Linux program is linked with the system's libc.
