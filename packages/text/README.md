# text

UTF-8 text: a string that can grow, searching, splitting, characters and the parsing of numbers.

```toml
[dependencies]
text = "0.1"
```

```cpp
import io;
import text;

int main() {
    for (auto line : text::lines("width = 80\nheight = 25\n")) {
        auto halves = text::split_once(line, "=");
        auto value = text::parse<int>(text::trim(halves->after));
        io::println("{}: {}", text::trim(halves->before), *value * 2);
    }
}
```

```text
width: 160
height: 50
```

## Overview

| Name | Use it for |
|---|---|
| [`String`](#string) | Text that you build or keep |
| [Making strings](#making-strings) | `concat`, `join`, `repeat`, and small or capital letters |
| [Searching](#searching) | `contains`, `position_of`, `starts_with` |
| [Cutting](#cutting) | `split`, `lines`, `trim`, `strip_prefix` |
| [Numbers](#numbers) | `parse` |
| [Characters](#characters) | `characters`, `decode`, and checking UTF-8 |

- Functions take a `Str`, the view from [`core`](../core/README.md). A `String` converts to it.
- **Positions and sizes are in bytes**, not in characters.
- Functions that search or cut do not copy. Their results are views into the argument, which must
  live longer.
- To put values into text, use [`fmt`](../fmt/README.md).

## `String`

Owns text on the heap.

![A String owns its bytes, a Str refers to some of them](manual/string.svg)

A `Str` of a `String` is valid until the `String` is changed or destroyed. Copies are explicit, with
`clone()`. All functions that add text panic if there is no memory.

| Make one | |
|---|---|
| `String()`, `String("text")` | |
| `String::from_utf8(bytes)` | A `Result`. Fails with `InvalidUtf8` if the bytes are not UTF-8 |
| `String::from_utf8_lossy(bytes)` | Always works: wrong bytes become `U+FFFD` |
| `s.clone()` | A copy |

| Read | |
|---|---|
| `s.size()`, `s.is_empty()` | |
| `s.as_str()` | The view. Often not needed, because a `String` converts by itself |
| `s[index]` | A byte. Panics if the index is out of range |
| `s.slice(start, end)` | A part, without `end`. Panics if out of range |

| Change | |
|---|---|
| `s.append(text)` | Adds text. It may be a part of the same `String` |
| `s.push(character)` | Adds a `char` of ASCII or a `char32_t`. Panics if it is not valid |
| `s.insert(position, text)` | Inserts before the byte at `position` |
| `s.truncate(size)` | Removes everything from byte `size` on |
| `s.clear()` | Removes everything, but keeps the memory |
| `s.capacity()` | How many bytes fit without getting more memory |
| `s.reserve(additional)` | Makes room for so many more bytes |

`insert` and `truncate` panic if the position is in the middle of a character.

```cpp
text::String s("caf");
s.push(U'é');
s.append(" au lait");
s.insert(0, "un ");
io::println("{}, {} bytes", s, s.size());
```

```text
un café au lait, 16 bytes
```

## Making strings

| Call | Result |
|---|---|
| `concat(a, b, ...)` | Several texts in one |
| `join(parts, separator)` | The texts of a list, with the separator between them |
| `repeat(text, count)` | The text so many times |
| `to_ascii_lower(text)`, `to_ascii_upper(text)` | With small or capital letters. Changes only ASCII |
| `to_hex(bytes)` | Two hexadecimal digits for each byte |

```cpp
core::Str names[] = {"Ann", "Bob"};
io::println("{} {}", text::join(names, " & "), text::repeat("!", 3));
```

```text
Ann & Bob !!!
```

## Searching

| Call | Result |
|---|---|
| `contains(text, part)` | |
| `starts_with(text, prefix)`, `ends_with(text, suffix)` | |
| `position_of(text, part)`, `last_position_of(text, part)` | An `Option` with the first or last position |
| `is_same_ignoring_ascii_case(a, b)` | Whether `"Abc"` and `"aBC"` are the same |

## Cutting

| Call | Result |
|---|---|
| `split(text, separator)` | All parts, for a range-for. Panics if the separator is empty |
| `split_once(text, separator)` | An `Option` with the `Halves` `before` and `after` the first separator |
| `lines(text)` | All lines without their ends, for a range-for |
| `trim(text)`, `trim_start(text)`, `trim_end(text)` | Without spaces, tabs and line ends |
| `strip_prefix(text, prefix)`, `strip_suffix(text, suffix)` | An `Option` with the rest, if the text starts or ends so |

`split` and `lines` return a `Split`. It looks for the next part only when the loop gets there. Two
separators with nothing between them give an empty part:

```cpp
for (auto part : text::split("a,,b", ","))
    io::print("[{}]", part);
if (auto name = text::strip_suffix("main.cpp", ".cpp"))
    io::println(" {}", *name);
```

```text
[a][][b] main
```

## Numbers

| Call | Result |
|---|---|
| `parse<i32>(text)` | An integer, with an optional sign |
| `parse<u32>(text, 16)` | With another base, from 2 to 36. There are no prefixes such as `0x` |
| `parse<f64>(text)` | A number such as `-1.5e3`, `inf` or `nan`. Rounds to the nearest value |
| `parse_hex(text, bytes)` | Fills `bytes` from two hexadecimal digits for each. There must be exactly so many |

All return a `Result` and fail with a `ParseError`. The whole text must be the number, so use `trim`
first if there may be spaces.

| `ParseErrorKind` | |
|---|---|
| `ParseErrorKind::empty` | There is no number |
| `ParseErrorKind::invalid` | Something is not a digit |
| `ParseErrorKind::out_of_range` | The number does not fit the type |

`ParseError` has a `kind` and a `message()`.

```cpp
for (core::Str word : {core::Str("42"), core::Str("x"), core::Str("300")}) {
    if (auto n = text::parse<core::u8>(word))
        io::println("{}", *n);
    else
        io::println("'{}': {}", word, n.error());
}
```

```text
42
'x': the text has the wrong form
'300': the value is out of range
```

## Characters

| Call | Result |
|---|---|
| `characters(text)` | All characters as `char32_t`, for a range-for. The type is `Characters` |
| `count_characters(text)` | How many there are |
| `decode(text)` | The first one, as a `Decoded`. Panics if the text is empty |
| `as_utf8(bytes)` | An `Option` with the bytes as `Str`, if they are valid UTF-8 |
| `position_of_invalid(bytes)` | An `Option` with the position of the first wrong byte |

Wrong bytes are no error when text is read: each one counts as a `replacement_character`, `U+FFFD`.

`Decoded` has the members `character`, `size` in bytes, and `is_valid`. `InvalidUtf8` has the
`position` of the first wrong byte, and a `message()`.

```cpp
core::Str word = "naïve";
io::println("{} bytes, {} characters", word.size(), text::count_characters(word));
```

```text
6 bytes, 5 characters
```

## For packages that format numbers

| Call | Result |
|---|---|
| `shortest_decimal(value)` | The fewest digits that give the same number when they are read |
| `rounded_decimal(value, decimals)` | Rounded to so many digits after the point |
| `parse_digits(digits, base)`, `parse_f32(text)`, `parse_f64(text)` | What `parse` uses |

Both of the first return a `Decimal`: the number 0.`digits` * 10^`exponent`, with `size` digits.
There are at most `max_decimals` after the point.

## See also

- [`regex`](../regex/README.md): searching with patterns
- [`fmt`](../fmt/README.md): values as text
- [`core`](../core/README.md): `Str`, `Option` and `Result`
- [`collections`](../collections/README.md): `Vec<String>` for lists of text
