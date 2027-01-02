# json

Reads and writes JSON (RFC 8259).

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

```cpp
json::Value user;
user.set("name", "Ann");
user.set("age", 31);
user.find_or_insert("tags").push("new");
io::println("{}", user);
```

```text
{"name": "Ann", "age": 31, "tags": ["new"]}
```

## Functions

| Call | Result |
|---|---|
| `parse(text)` | A `core::Result<Value, Error>`. Reads one value, with at most 64 arrays and objects inside each other |
| `quote(text)` | The text in double quotes, as it must be written in JSON. For programs that write JSON without a `Value` |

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

### Writing

| Call | Result |
|---|---|
| `{}` in `fmt` and `io` | The value in one line |
| `v.to_lines()` | A line for each member and item, for files that people read. Ends with a newline |
| `v.set(key, x)` | Sets a member, and returns it. A new one comes last |
| `v.push(x)` | Adds an item to an array, and returns it |
| `v.find_or_insert(key)` | The first member with this key, to change it. Null if it is new |
| `v.remove(key)` | Removes all members with this key. Returns whether there was one |
| `Value::make(x)` | A `Value` from `x` |
| `v.clone()` | A copy |

- `x` can be a bool, a number, a text, `core::none`, an `Option` or a list of these, or a `Value`.
  Move the last one, or use `clone()`.
- A new `Value` is null. The first `set` or `find_or_insert` makes it an object, and the first
  `push` an array. If it is something else, they panic.
- An empty array is `json::Value{.kind = json::Kind::array}`, and an empty object the same with
  `object`.
- Infinite numbers and NaN do not exist in JSON: `make`, `set` and `push` panic.

```cpp
auto root = *json::parse(R"({"window": {"width": 80}, "old": true})");
root.find_or_insert("window").set("width", 100);
root.remove("old");
io::print("{}", root.to_lines());
```

```text
{
  "window": {
    "width": 100
  }
}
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
