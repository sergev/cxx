# fmt

Formatting of values as text. The compiler checks the format against the types of the arguments, so
mistakes do not wait until the program runs.

```toml
[dependencies]
fmt = "0.1"
```

```cpp
import fmt;
import io;

int main() {
    auto line = fmt::format("{} of {:>5}: {:.1}%", 3, "ten", 30.0);
    io::println("{}", line);
}
```

```text
3 of   ten: 30.0%
```

To print, use `io::println` with the same formats; see [`io`](../io/README.md).

## Overview

| Name | Use it for |
|---|---|
| [`format`, `append`, `write`](#functions) | Making text |
| [Options](#options) | What can be inside the braces |
| [Values](#values) | What can be formatted, and how it looks |
| [`Formatter`](#formatter) | Formatting types of your own |
| [`ByteCount`](#bytecount) | Numbers of bytes for people |

## Functions

| Call | Result |
|---|---|
| `format(text, args...)` | A new `String` |
| `append(string, text, args...)` | Adds to a `String` |
| `write(sink, text, args...)` | Writes piece by piece to a `Sink`, without the heap |

Each `{}` stands for the next argument. `{{` and `}}` stand for single braces.

The format must be a literal. It converts to a `Format<Args...>`, which checks it. Use this type for
a function of your own that takes a format:

```cpp
import core;
import fmt;
import io;
import text;

template <class... Args>
void warn(fmt::Format<core::Identity<Args>...> format, const Args&... args) {
    text::String line("warning: ");
    fmt::append(line, format, args...);
    io::println("{}", line);
}

int main() {
    warn("{} files are missing", 2);
}
```

```text
warning: 2 files are missing
```

`f.text()` returns the text of a `Format`.

## Options

They come after a colon, in this order. All are optional.

![The options in the format {:*>+10.2}](manual/options.svg)

| Option | Meaning |
|---|---|
| fill | Any ASCII character, only before an alignment. Normally a space |
| align | `<` left, `>` right, `^` center. Normally numbers are on the right, others on the left |
| `+` | Writes the sign of positive numbers too |
| `0` | Fills with zeros after the sign. Not together with an alignment |
| width | The smallest number of characters. `{}` takes it from the next argument |
| `.2` | Digits after the point, for floating-point numbers |
| type | For integers `x`, `X` (base 16), `b` (2) or `o` (8). For floating-point numbers `e`: `1.5e7` |

```cpp
io::println("[{:6}] [{:<6}] [{:*^6}]", 42, 42, "ab");
io::println("[{:06}] [{:+}] [{:x}] [{:08b}]", -42, 42, 255, 5);
io::println("[{:.2}] [{:8.1}] [{:e}]", 3.14159, 2.5, 15000000.0);
io::println("[{:{}}]", "ab", 4);
```

```text
[    42] [42    ] [**ab**]
[-00042] [+42] [ff] [00000101]
[3.14] [     2.5] [1.5e7]
[ab  ]
```

## Values

| Type | Text |
|---|---|
| `Str`, `String`, literals | As they are |
| Integers, `bool`, characters | `42`, `true`, `x` |
| Floating-point numbers | As many digits as are needed to read the same number back: `0.1`, `1.0`, `1e16` |
| Pointers | `0xabc` |
| `Option<T>` | The value, or `none` |
| Arrays, `Span`, `Vec` | `[1, 2, 3]` |
| Errors: everything with a function `Str message()` | The message |
| Types with a function `format_to` | What it writes |

`Formattable<T>` is the concept of all these types. A pointer `const char*` does not belong to them,
because it may or may not be text; use `Str::from_c`.

## `Formatter`

To format a type of your own, define the function `format_to` next to it:

```cpp
import fmt;
import io;

struct Point {
    int x, y;
};
void format_to(fmt::Formatter& out, const Point& p) {
    out.print("({}, {})", p.x, p.y);
}

int main() {
    io::println("[{}] [{:>8}]", Point{1, 2}, Point{3, 4});
}
```

```text
[(1, 2)] [  (3, 4)]
```

The width and the alignment work without any code for them.

| Call | Result |
|---|---|
| `out.print(text, args...)` | Writes formatted text |
| `out.write(text)` | Writes text as it is |
| `out.write_padded(text, normal_align)` | Writes text with the fill characters that the options ask for |
| `out.spec()` | The options, as a `Spec` |

`Spec` has the members `fill`, `align`, `plus`, `zeros`, `width`, `decimals` (-1 if not given) and
`type` (0 if not given). `Align` is `normal`, `left`, `center` or `right`.

## `ByteCount`

A number of bytes for people. A KB is 1000 bytes. The member is called `count`.

```cpp
io::println("{}, {}", fmt::ByteCount{999}, fmt::ByteCount{20'000'000});
```

```text
999 bytes, 20.0 MB
```

## `Sink`

Where formatted text goes: a pointer `target`, and a function `write` that gets it and the next
piece. `sink_for(string)` makes one that appends to a `String`. With a `Sink` of its own, a program
without a heap can format too.

```cpp
core::usize size = 0;
fmt::Sink counter{&size, [](void* target, core::Str piece) {
    *static_cast<core::usize*>(target) += piece.size();
}};
fmt::write(counter, "{} {}", 12345, true);
io::println("{} bytes", size);
```

```text
10 bytes
```

## See also

- [`io`](../io/README.md): `print` and `println`
- [`text`](../text/README.md): `String`, and `parse` for the way back
