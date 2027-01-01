# toml

Reads configuration files in a part of the format TOML.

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

**Supported:** tables, arrays of tables, inline tables, arrays, strings on one line, integers and
booleans.

**An error:** floating-point numbers, dates, strings of several lines, and names with dots before
`=`.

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
| `Kind::boolean` | `boolean` |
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

`origin` is for the parser itself. It says how a table was written (`Origin::value`, `header`,
`implicit` or `list`), which decides whether a later header may add to it.

## `Error`

| Member | |
|---|---|
| `e.line` | Where the problem is, from 1 |
| `e.description`, `e.message()` | What it is |
| `e.clone()` | A copy |

## See also

- [`json`](../json/README.md): the same for JSON
- [`fs`](../fs/README.md): `read_text` for the file
