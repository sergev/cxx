# Library style

Rules for the packages in `packages/`. The design rules in the [README](../README.md)
come first; this file adds the details.

## Names

| What | Style | Example |
|---|---|---|
| Types, concepts, template parameters | `PascalCase` | `Option`, `Integer`, `T` |
| Functions, variables, constants, enumerators | `snake_case` | `read_line`, `max_of` |
| Private members | `snake_case_` | `size_` |
| Number types | short, lower case | `u8`, `i64`, `usize`, `f64` |

- A name does not repeat its namespace: `io::Error`, not `io::IoError`.
- A function that returns a property is called after it: `size()`, not `get_size()`.
- The same thing has the same name everywhere:

  | Name | Meaning |
  |---|---|
  | `size()`, `is_empty()`, `first()`, `last()` | of everything that has elements |
  | `position_of(...)` | where something is, as an index; nothing if it is not there |
  | `find(...)` | the thing itself, as a reference; nothing if it is not there |
  | `insert(...)`, `remove(...)` | return whether they changed something, if that is not certain |
  | `take(...)`, `pop()` | remove and return the thing |
  | `T::parse(text)`, `text::parse<T>(text)` | read a value from text; fail with `text::ParseError` |
  | `from_x(...)`, `to_x()` | convert from and to another form |
  | `as_x()` | the same thing seen in another way, without a copy |
  | `make(...)` | a static function that builds an object from its arguments |
  | `create()` | a static function that gets something new: a file, a key, a generator |
  | `try_x(...)` | reports a failure for which `x(...)` panics or waits |

- A constructor that converts is `explicit`, unless it only wraps a view or a value
  (`Str` from a literal, `Option<T>` from `T`).

## Errors and panics

- **Return `Result`** when correct code can meet the failure: a missing file, wrong input,
  a lost connection.
- **Return `Option`** when absence is an ordinary answer: text not found, end of a list.
- **Panic** when the caller made a mistake: an index out of range, the value of an empty
  `Option`. The documentation says so: "Panics if ...".
- **Running out of memory panics.** Nearly every program would do the same, and handling it
  everywhere would hide the errors that matter. Code that can continue without the memory
  uses the `Allocator` interface directly, which reports the failure.
- An error type has a member `kind`, if there are several, of the type `ErrorKind`. A text that it
  owns is called `description`.
- An error type has a function `Str message() const`, which gives a few words in lower case.
  `fmt` uses it to format the error.
- An error type that owns memory also has `clone()`. Then `return r.error();` passes it on.
- A function that may panic because of its arguments takes `core::Location at =
  core::Location::here()` as its last parameter, so that the message names the caller.
- A panic does not run destructors.

## Memory

- Copying something that owns memory is explicit: such types have `clone()` and no copy
  constructor. Moving is always cheap and leaves an empty object behind.
- A package that does not need the heap does not import `alloc`. It also has no virtual
  destructors, because they need `operator delete`.
- Code that copies values of any type calls `core::clone(value)`, which does the right thing for
  both kinds.
- Views (`Str`, `Span`) do not own anything. A function takes a view and returns an owner,
  or a view into its argument.

## Threads

- Different threads may use different objects at the same time, and may read the same one. For
  everything else they need the package `sync`, unless the comment of a type says that it is
  safe.
- Global variables of the library are safe for threads: the heap, `static` variables in
  functions, and printing.

## Files

- Every package has its own `LICENSE`, because its archive is all that a user gets.
- `src/lib.cppm` only re-exports partitions and describes the package in a comment.
- One partition holds one type, or one group of functions that belong together.
- Long function bodies go into implementation files. Editing those recompiles one file;
  editing a partition recompiles everything that imports it.
- Helpers that a template or an `inline` function uses must not be `static`, because other
  files need them too. Without `export` they are still invisible outside the package.
- Code for one system is in files called `*.macos.*` and `*.linux.*`, and only in `sys`.

## `inline`

In a module, a function defined inside a class is not `inline` by itself, and other files
then really call it. So:

- Mark short functions `constexpr` if they can be, otherwise `inline`.
- Templates need neither.
- Leave the rest without it.

## Comments

- Every exported name has a comment before it, unless the name already says everything.
  It tells what the caller gets, when the function fails, and when it panics.
- Comments explain why, not what the next line does.

## Manuals

Every package has a manual, `README.md`, which the website shows too. Look at the one of
`collections` first.

- **Terse.** First what the package is for, then a small program, an overview, and a section for each
  type or group of functions: a table of the calls, and a short example.
- It mentions every exported name. The names of members are in the section of their type.
- It says when a call fails, panics, or needs care. It does not explain how the code works.
- Links lead to other manuals (`../text/README.md`) or to addresses with `https://`.
- Pictures are SVG files in `manual/`, and only where they say more than words. They must be readable
  on a light and on a dark page.

`packages/manuals.py` checks this, and compiles the blocks with the language `cpp`:

| Block | Check |
|---|---|
| Starts with `import`, and has a `main` | Is a program, and must run |
| Starts with `import`, without a `main` | Must compile. For functions that return errors, or need a network |
| Anything else | Statements. Packages that they name are imported |
| `cpp fragment` | None. Only for what cannot compile alone |

If a block with the language `text` follows a program or statements, it must be what they print.

`make manual` shows how the website will look.

## Tests

- Every package has `tests/`, with a file for each partition.
- New packages have an example in `examples/`. It needs no input and ends with status 0, because
  `packages/test.sh` runs it.
- Each error and each documented panic has a test.
- Test cases are `static`, and helper types are in an unnamed namespace, because all test files
  are linked into one program.
