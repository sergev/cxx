# Sanitizers

With `--sanitize`, a program looks for its own mistakes while it runs. `cxx build`, `cxx run` and
`cxx test` have this option. Release 0.1.0 does not.

```
cxx test --sanitize address,undefined
cxx run --sanitize thread
```

| Name | Finds | macOS | Linux |
|---|---|---|---|
| `address` | Memory used after it was returned, or beyond its end, on the heap and the stack | yes | no |
| `undefined` | Overflow of signed integers, wrong shifts, null references and similar | yes | without messages |
| `thread` | Data races: threads that use the same variable without a lock | yes | no |

- A program stops at the first mistake, so a test fails.
- `address` and `thread` do not work together.
- Everything is compiled with the option, also the library. The results have directories of their
  own, such as `build/test-address`. Tests take several times as long.
- It works with `--release` too. This is faster, but the places in messages are less exact.

## Why Linux has less

The runtimes of `address`, `thread` and of the messages of `undefined` are written for programs with
libc, and ours have none on Linux. Without a runtime, `undefined` can still stop the program with an
instruction that is not allowed. `cxx` then says that this has happened. A debugger shows where, and
Clang also gives it the reason.

So look for such mistakes on macOS if you can. Most of them do not depend on the system.

## The heap

The package `alloc` has a heap of its own, and `address` cannot see what happens inside. So with
`address` or `thread`, `alloc` takes all memory from `malloc`. This needs `alloc` 0.1.1 or later;
with an older one `cxx` warns. Because of this, memory that was returned is not used again for a
while, and tests must not expect it.

## In this repository

CI runs the tests of all packages with `address,undefined` on macOS and with `undefined` on Linux,
and those of `sync` and `thread` with `thread` on macOS. All packages have passed with `thread` too,
but this takes three minutes.