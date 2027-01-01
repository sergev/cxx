# test

Test cases and assertions. `cxx test` builds all files in `tests/` into one program and runs it.

```toml
[dev-dependencies]
test = "0.1"
```

```cpp
import core;
import test;
import text;

static test::Case trims{"trim removes spaces", [] {
    test::equal(text::trim("  a b "), "a b");
    test::check(text::trim(" ").is_empty());
}};

static test::Case range{"an index that is too large panics", [] {
    test::panics([] { (void)core::Str("abc")[3]; }, "out of range");
}};
```

```text
$ cxx test            # all tests
$ cxx test trim       # only tests whose names contain "trim"
```

## Overview

| Name | Use it for |
|---|---|
| [`Case`](#case) | A test |
| [Assertions](#assertions) | `check`, `equal`, `not_equal`, `panics`, `fail` |
| [`run`](#own-programs) | Programs that run the tests themselves |

## `Case`

A test is a global object that registers itself: a name, and a function without parameters.

- Make it `static`, and put helper types into an unnamed namespace. All test files are one program,
  so the same name in two files would clash.
- Each name should be unique within the package.
- The tests use the package as everybody else does: `import` it, and use what it exports.

## Assertions

| Call | Passes if |
|---|---|
| `check(condition)` | The condition is true |
| `equal(a, b)` | `a == b` |
| `not_equal(a, b)` | Not `a == b` |
| `panics(function)` | The function panics |
| `panics(function, part)` | It panics, and the message contains this text |
| `fail(message)` | Never. For conditions of your own |

An assertion that fails is reported with its place, and the test goes on. `equal` and `not_equal`
also print both values, if [`fmt`](../fmt/README.md) can format them.

A panic ends the test, but not the others. What the test owned is then not released.

An assertion in a function of your own can name the line that called it. Pass the place on as the
last argument:

```cpp
import core;
import test;

static void is_even(int n, core::Location at = core::Location::here()) {
    test::check(n % 2 == 0, at);
}

static test::Case evens{"even numbers", [] {
    is_even(2);
    is_even(40);
}};
```

A test may start threads. Assertions work in them too, but a panic there ends the whole program,
unless it is inside `panics`.

## Own programs

`test::run()` runs all tests and returns the status for `main`: 0 if all pass. If the program has an
argument, it runs only the tests whose names contain it. `cxx test` makes a program that calls it,
so there is normally no need to do so.

## See also

- [`fmt`](../fmt/README.md): `format_to`, which lets `equal` print your own types
- [`core`](../core/README.md): panics and `Location`
