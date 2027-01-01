# json

Reads JSON (RFC 8259). To write it, format it yourself, and use `quote` for texts.

```toml
[dependencies]
json = "0.1"
```

```cpp
import io;
import json;
import text;

int main() {
    auto root = json::parse(R"({"users": [{"name": "Ann", "age": 31}, {"name": "Bob", "age": 25}]})");
    if (!root) {
        io::eprintln("byte {}: {}", root.error().position, root.error());
        return 1;
    }
    for (const json::Value& user : root->find("users")->items)
        io::println("{} {}", user.find("name")->string, *text::parse<int>(user.find("age")->string));
    return 0;
}
```

```text
Ann 31
Bob 25
```

## Functions

| Call | Result |
|---|---|
| `parse(text)` | A `core::Result<Value, Error>`. Reads one value, with at most 64 arrays and objects inside each other |
| `quote(text)` | The text in double quotes, as it must be written in JSON |

## `Value`

The `kind` says which member has the contents:

| `Kind` | Member |
|---|---|
| `Kind::null` | |
| `Kind::boolean` | `boolean` |
| `Kind::number` | `string`: the number as it was written. Read it with `text::parse` as the type that you need |
| `Kind::string` | `string` |
| `Kind::array` | `items`, a `Vec<Value>` |
| `Kind::object` | `members`, a `Vec<Value>` in the order of the text. Each has its `key` |

`v.find(key)` returns an `Option` with the first member of an object that has this key.

Data from outside can have any form. Check the `kind`, and whether `find` has found something:

```cpp
auto root = json::parse(R"({"port": "high"})");
auto port = root->find("port");
if (!port || port->kind != json::Kind::number)
    io::println("'port' must be a number");
```

```text
'port' must be a number
```

## `Error`

| Member | |
|---|---|
| `e.position` | Where the problem is, in bytes from the start |
| `e.description`, `e.message()` | What it is |
| `e.clone()` | A copy |

## See also

- [`toml`](../toml/README.md): the same for configuration files
- [`text`](../text/README.md): `parse` for numbers
