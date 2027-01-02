# regex

Regular expressions, whose time grows only linearly with the text.

```toml
[dependencies]
regex = "0.1"
```

```cpp
import core;
import io;
import regex;

int main() {
    auto date = regex::Regex::compile("(\\d{4})-(\\d\\d)-(\\d\\d)");
    if (!date) {
        io::eprintln("position {}: {}", date.error().position, date.error());
        return 1;
    }
    const core::Str text = "from 2026-12-31 to 2027-01-02";
    for (const regex::Match& match : date->find_all(text))
        io::println("{} at {}", match.text, match.position);
    io::println("{}", date->replace_all(text, "$3.$2.$1"));
}
```

```text
2026-12-31 at 5
2027-01-02 at 19
from 31.12.2026 to 02.01.2027
```

## Overview

| Name | What it is |
|---|---|
| [`Regex`](#the-class-regex) | A pattern that is ready for searching |
| [`Options`](#options) | How to read the pattern, and limits |
| [`Match`](#match), [`Captures`](#captures) | What was found, without and with its groups |
| [Patterns](#patterns) | What can be written in a pattern |
| `escape(text)` | A pattern that matches exactly this text |
| [`Error`](#error) | What is wrong with a pattern |

- **No pattern is slow.** Many other libraries need exponential time for some of them, such as
  `(a|aa)*b`. Here, one search never needs more steps than the size of the text times the size of
  the pattern, and usually only one look into a table for each byte.
- What would make this impossible does not exist: references to groups such as `\1`, and conditions
  for the text around a match such as `(?=...)`.
- If there are several matches, it prefers the same one as Perl, Python and most other languages.

## The class `Regex`

Compile a pattern once, and use it many times. Different threads can use the same `Regex` at the
same time.

| Call | Result |
|---|---|
| `Regex::compile(pattern, options)` | A `Result<Regex>`. The options may be left out |
| `r.is_match(text)` | Whether there is a match anywhere. The fastest question |
| `r.find(text, from)` | An `Option<Match>` with the first one, at `from` or later |
| `r.captures(text, from)` | An `Option<Captures>`, which also has the groups. Takes longer |
| `r.find_all(text)` | All of them, for a range-for. The type is `Matches` |
| `r.split(text)` | A `Vec<Str>` with the parts between the matches |
| `r.replace_all(text, replacement)` | A `String` with something else for each match |
| `r.replace_first(text, replacement)` | The same for the first match only |
| `r.replace_all(text, function)` | A function gets the `Captures`, and returns a `String` |
| `r.group_count()`, `r.group_name(i)` | The groups. The whole match is group 0, and counts too |
| `r.pattern()` | The text from which it was made |
| `r.clone()` | The same pattern again, without a real copy |

`from` may be left out. It panics if it is after the end of the text. What is before it still counts
for `^` and `\b`.

Matches do not overlap. One can be empty: `a*` finds three in `baac`, of which the second is `aa`.

To get the groups of all matches, ask for them at each position:

```cpp
auto setting = regex::Regex::compile("(?<name>\\w+)=(?<value>\\w*)");
const core::Str text = "width=80, color=, depth=3";
for (const regex::Match& match : setting->find_all(text)) {
    auto parts = setting->captures(text, match.position);
    io::println("{}: '{}'", (*parts)["name"]->text, (*parts)["value"]->text);
}
```

```text
width: '80'
color: ''
depth: '3'
```

### Replacements

| In the replacement | |
|---|---|
| `$1`, `${1}` | What the group has matched, or nothing if it was not used |
| `${name}` | The same for a group with a name |
| `$0` | The whole match |
| `$$` | A `$` |

Anything else after a `$` panics, and so does a group that does not exist. A function can return
everything:

```cpp
auto number = regex::Regex::compile("\\d+");
io::println("{}", number->replace_all("7 apples, 12 pears", [](const regex::Captures& c) {
    return fmt::format("{}", *text::parse<int>(c[0]->text) * 2);
}));
```

```text
14 apples, 24 pears
```

## `Options`

| Member | Default | In the pattern | |
|---|---|---|---|
| `ignore_case` | `false` | `(?i)` | Small and large letters are the same, but only those of ASCII |
| `multi_line` | `false` | `(?m)` | `^` and `$` also match at the start and end of each line |
| `dot_matches_newline` | `false` | `(?s)` | `.` also matches the end of a line |
| `size_limit` | 50,000 steps | | Larger patterns are an error |
| `memory_limit` | 4 MiB | | For each thread that searches at the same time. With less, some patterns are slower |

For patterns from strangers, choose a smaller `size_limit`: the time can grow with it.

## `Match`

Has a `position` in bytes, the `text`, which is a part of the one that was searched, and an `end()`.

## `Captures`

| Call | Result |
|---|---|
| `c[1]` | An `Option<Match>` with a group. Nothing if it was not used. `c[0]` is the whole match |
| `c["name"]` | The same for a group with a name |
| `c.size()` | The number of groups, with the whole match |

Both panic if there is no such group. If a group is repeated, this is what it has matched last.

## Patterns

In C++, write `\\` for each `\`, or use `R"(...)"`.

| Characters | |
|---|---|
| `a`, `é` | This character |
| `.` | Any character except the end of a line |
| `[abc]`, `[a-z]`, `[^a-z]` | One of these; or any other one |
| `\d`, `\w`, `\s` | A digit; a letter, digit or `_`; a space, tab or end of line. Only ASCII |
| `\D`, `\W`, `\S` | Any other character |
| `[[:alpha:]]`, `[[:^alpha:]]` | The classes of POSIX, and `word` |
| `\n`, `\t`, `\r`, `\f`, `\v` | As in C++ |
| `\x41`, `\x{1f600}`, `\u20ac` | The character with this number |
| `\.`, `\*`, `\[` ... | The sign itself |

| Repeats | |
|---|---|
| `a*`, `a+`, `a?` | Any number; at least one; one or none |
| `a{3}`, `a{2,}`, `a{2,5}` | So many, up to 1000 |
| `a*?`, `a+?`, `a??`, `a{2,5}?` | The same, but as few as possible |

| Combinations | |
|---|---|
| `ab`, `a\|b` | One after the other; the first that is possible |
| `(ab)` | A group, which `captures` shows |
| `(?<name>ab)`, `(?P<name>ab)` | A group with a name |
| `(?:ab)` | Only keeps things together |
| `(?i)`, `(?i:ab)`, `(?-i)` | Options from here to the end of the group; inside; not any more |

| Conditions | |
|---|---|
| `^`, `$` | The start and the end of the text, or of a line with `multi_line` |
| `\A`, `\z` | Always those of the text |
| `\b`, `\B` | The edge of a word; no edge |

Differences from other libraries:

- `$` does not match before an end of line at the end of the text.
- The text should be UTF-8. Bytes that are not valid match nothing, not even `.`.
- One search is linear, but `find_all` is many searches. With a pattern such as `a.*z|a`, each of
  them may have to look at the whole rest of a text without a `z`.

## `Error`

`compile` returns a `Result<T>`, which is `core::Result<T, regex::Error>`. An `Error` has a
`position` in the pattern, a `description` and a `message()`.

```cpp
auto wrong = regex::Regex::compile("a(b");
io::println("position {}: {}", wrong.error().position, wrong.error());
```

```text
position 1: a ')' is missing
```

## See also

- [`text`](../text/README.md): searching for ordinary text, which needs no pattern
