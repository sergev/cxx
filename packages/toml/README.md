# toml

Reads configuration files in the format [TOML](https://toml.io) 1.1.

```toml
[dependencies]
toml = "0.1"
```

```cpp
import io;
import toml;

int main() {
    auto root = toml::parse("name = \"demo\"\n[window]\nwidth = 80\n");
    if (!root) {
        io::eprintln("settings.toml:{}: {}", root.error().line, root.error());
        return 1;
    }
    if (auto window = root->find("window"))
        if (auto width = window->find("width"); width && width->kind == toml::Kind::integer)
            io::println("{} {}", root->find("name")->string, width->integer);
    return 0;
}
```

```text
demo 80
```

At most 32 tables and arrays can be inside each other. An integer must fit into an `i64`.

## Functions

| Call | Result |
|---|---|
| `parse(text)` | A `core::Result<Value, Error>` with the table that contains everything |
| `quote(text)` | The text in double quotes, as it must be written in a file |
| `name(kind)` | For messages: "a string", "an integer" and so on |

## `Value`

The `kind` says which member has the contents:

| `Kind` | Member |
|---|---|
| `Kind::string` | `string` |
| `Kind::integer` | `integer`, an `i64` |
| `Kind::floating` | `floating`, an `f64`. It can be infinite or NaN |
| `Kind::boolean` | `boolean` |
| `Kind::date_time` | `date`, `time` and `offset_minutes`, the difference from UTC |
| `Kind::local_date_time` | `date` and `time`. The file does not say in which time zone |
| `Kind::date` | `date`, a [`time::Date`](../time/README.md#date) |
| `Kind::time` | `time`, a [`time::TimeOfDay`](../time/README.md#timeofday). Digits after the nanoseconds are dropped |
| `Kind::array` | `items`, a `Vec<Value>`. An array of tables `[[a]]` is one too |
| `Kind::table` | `members`, a `Vec<Value>` in the order of the file. Each has its `key` |

Each `Value` also has the `line` where it starts, from 1, for messages about wrong settings.
`v.find(key)` returns an `Option` with the member of a table that has this key.

```cpp
auto root = toml::parse("size = 5\ncolour = \"red\"\n");
for (const toml::Value& member : root->members)
    if (member.key != "size")
        io::println("line {}: there is no setting '{}'", member.line, member.key);
```

```text
line 2: there is no setting 'colour'
```

A number without a point is an integer. So where a fraction makes sense, accept both kinds:

```cpp
auto root = toml::parse("scale = 2\nstart = 2026-12-31T18:30:00+01:00\n");
auto scale = root->find("scale");
core::f64 factor = scale->kind == toml::Kind::integer ? core::f64(scale->integer) : scale->floating;
auto start = root->find("start");
io::println("{} {}", factor, time::DateTime(start->date, start->time, start->offset_minutes));
```

```text
2.0 2026-12-31T18:30:00+01:00
```

`origin` is for the parser itself. It says how a table was written (`Origin::value`, `header`,
`implicit`, `dotted` or `list`), which decides whether a later line may add to it.

## `Error`

| Member | |
|---|---|
| `e.line` | Where the problem is, from 1 |
| `e.description`, `e.message()` | What it is |
| `e.clone()` | A copy |

## See also

- [`json`](../json/README.md): the same for JSON
- [`fs`](../fs/README.md): `read_text` for the file
