# collections

Containers that own their elements: an array that grows, a queue with two ends, a hash table and a
set.

```toml
[dependencies]
collections = "0.1"
```

```cpp
import collections;
import io;
import text;

int main() {
    collections::Map<text::Str, int> counts;
    for (auto word : text::split("the cat and the dog", " "))
        counts.find_or_insert(word)++;
    for (auto [word, count] : counts)
        io::println("{} {}", word, count);
}
```

```text
the 2
cat 1
and 1
dog 1
```

## Overview

| Type | Use it for |
|---|---|
| [`Vec<T>`](#vect) | A list. The usual choice |
| [`Deque<T>`](#dequet) | A queue: adding and removing at both ends |
| [`Map<K, V>`](#mapk-v) | Finding values by their keys |
| [`Set<T>`](#sett) | Finding out whether something is there; removing duplicates |

These rules hold for all of them:

- **Copies are explicit.** `clone()` copies a container. Moving one is cheap and leaves it empty.
- **Changes move elements.** References, iterators and slices are valid only until the next change.
- **Absence is an `Option`.** `first()`, `pop()` and `find()` return nothing if there is nothing.
- **Mistakes panic**, such as an index that is out of range. So does a lack of memory.
- `a == b` compares the elements.
- `io::println("{}", list)` prints a list as `[1, 2, 3]`.

## `Vec<T>`

Elements next to each other on the heap. A `Vec` converts to `core::Span`, so a function that only
reads a list should take a `Span<const T>`.

![A Vec with four elements and room for two more](manual/vec.svg)

When the room is used up, the `Vec` gets half as much again and moves its elements there. So adding
an element takes constant time on average.

| Make one | |
|---|---|
| `Vec<i32>{1, 2, 3}` | With copies of these elements |
| `Vec<T>::of(move(a), move(b))` | The same for elements that can only be moved |
| `Vec<T>::filled(size, value)` | `size` copies of a value |
| `Vec<T>::with_capacity(capacity)` | Empty, with room for so many elements |
| `v.clone()` | A copy |

| Read | |
|---|---|
| `v.size()`, `v.is_empty()` | |
| `v[index]` | An element. Panics if the index is out of range |
| `v.first()`, `v.last()` | An `Option` with a reference |
| `v.slice(start, end)`, `v.slice_from(start)` | A `Span` of a part, without `end`. Panics if out of range |
| `v.data()` | A pointer to the first element |
| `Vec<T>::Value` | The type `T`, for generic code |

| Add | |
|---|---|
| `v.push(value)` | At the end. Returns a reference to the new element |
| `v.emplace(args...)` | The same, but constructs the element from `args` |
| `v.append(span)` | Copies of all elements of a list |
| `v.append(move(other))` | Moves all elements of another `Vec` |
| `v.insert(index, value)` | Before the element at `index`. Moves all that follow |
| `v.resize(size, value)` | Changes the size. New elements are copies of `value` |

| Remove | |
|---|---|
| `v.pop()` | Removes and returns the last element, as an `Option` |
| `v.take(index)` | Removes and returns an element, and closes the gap |
| `v.take_unordered(index)` | Faster: fills the gap with the last element |
| `v.remove_range(start, end)` | Removes a part, without `end` |
| `v.retain(keep)` | Keeps the elements for which `keep(element)` is true |
| `v.truncate(size)` | Removes everything from index `size` on |
| `v.clear()` | Removes everything, but keeps the memory |

| Memory | |
|---|---|
| `v.capacity()` | How many elements fit without getting more memory |
| `v.reserve(additional)` | Makes room for so many more elements |

```cpp
collections::Vec<int> v{5, 8, 13};
v.push(21);
v.insert(0, 3);                                   // 3 5 8 13 21
v.retain([](int n) { return n % 2 == 1; });       // 3 5 13 21
int sum = 0;
for (int n : v.slice(1, 3))
    sum += n;                                     // 5 + 13
if (auto last = v.pop())
    io::println("{} {} {}", sum, *last, v);
```

```text
18 21 [3, 5, 13]
```

For sorting and searching see [`algo`](../algo/README.md).

## `Deque<T>`

A queue with two ends. Index 0 is the front. Functions without an end in their names work at the
back, as in a `Vec`.

![The elements a, b, c, d in a Deque, in two parts](manual/deque.svg)

The elements lie in a ring, so nothing moves when one is added or removed at the front. Therefore a
`Deque` does not convert to `Span`.

| Call | Result |
|---|---|
| `Deque<i32>{1, 2, 3}`, `d.clone()` | As for `Vec` |
| `d.size()`, `d.is_empty()`, `d[index]` | |
| `d.first()`, `d.last()` | An `Option` with a reference |
| `d.push(value)`, `d.push_front(value)` | Adds an element, and returns a reference to it |
| `d.pop()`, `d.pop_front()` | Removes and returns an element, as an `Option` |
| `d.clear()` | Removes everything, but keeps the memory |
| `d.capacity()`, `d.reserve(additional)`, `Deque<T>::Value` | As for `Vec` |

```cpp
collections::Deque<int> jobs{1, 2};
jobs.push(3);
jobs.push_front(0);
while (auto job = jobs.pop_front())
    io::print("{} ", *job);
```

```text
0 1 2 3
```

## `Map<K, V>`

A hash table. Each key occurs once.

![The table of a Map leads to entries that are in order](manual/map.svg)

A `Map` remembers the order in which keys were first added, and a loop gives the entries in this
order. So a program prints the same in every run.

**Keys** need `==` and a hash. Integers, characters, enums, pointers and text have both. For a type
of your own, define `hash_to` next to it; see [below](#own-types-as-keys). Floating-point numbers
cannot be keys.

Functions that search accept everything that can be compared to a key. So a `Map<String, V>` finds a
`Str` without making a `String`.

| Make one | |
|---|---|
| `Map<Str, i32>{{"one", 1}, {"two", 2}}` | With copies of these entries, each an `Item` |
| `m.clone()` | A copy |

| Find | |
|---|---|
| `m.find(key)` | An `Option` with a reference to the value |
| `m[key]` | The value of a key that must be there. Panics if it is not |
| `m.contains(key)` | Whether the key is there |
| `m.find_key(key)` | The key as it is stored, as an `Option` |
| `m.size()`, `m.is_empty()` | |

| Change | |
|---|---|
| `m.insert(key, value)` | Adds an entry, or replaces the value and returns false |
| `m.replace(key, value)` | The same, but returns the old value as an `Option` |
| `m.find_or_insert(key)` | The value. Adds `V()` first if the key is not there |
| `m.find_or_insert(key, make)` | The same, but adds what `make()` returns |
| `m.remove(key)` | Removes an entry. Returns whether it was there |
| `m.take(key)` | Removes an entry, and returns its value as an `Option` |
| `m.retain(keep)` | Keeps the entries for which `keep(key, value)` is true |
| `m.clear()`, `m.reserve(additional)` | As for `Vec` |

| Go through | |
|---|---|
| `for (auto [key, value] : m)` | All entries. `value` is a reference, and can be changed |
| `m.keys()`, `m.values()` | Only the keys or the values, for a range-for |

Each entry is an `Entry`, with the members `key` and `value`. It is an `EntryOf<V>`, or an
`EntryOf<const V>` if the `Map` is `const`.

```cpp
collections::Map<core::Str, int> ages{{"Ann", 31}, {"Bob", 25}};
ages.insert("Cid", 40);
if (auto age = ages.find("Bob"))
    ++*age;
for (auto [name, age] : ages)
    io::println("{} is {}", name, age);
int sum = 0;
for (int age : ages.values())
    sum += age;
io::println("{} years together", sum);
```

```text
Ann is 31
Bob is 26
Cid is 40
97 years together
```

### Own types as keys

```cpp
import collections;
import core;
import io;

struct Point {
    int x;
    int y;
    friend bool operator==(const Point&, const Point&) = default;
    friend void hash_to(core::Hasher& hasher, const Point& p) { hasher.add(p.x).add(p.y); }
};

int main() {
    collections::Map<Point, core::Str> names{{{0, 0}, "origin"}};
    io::println("{}", names[Point{0, 0}]);
}
```

```text
origin
```

## `Set<T>`

Different values, in the order in which they were added. It is a `Map` without values, so the rules
for keys and for searching are the same.

| Call | Result |
|---|---|
| `Set<i32>{1, 2, 3}`, `s.clone()` | As for `Vec` |
| `s.size()`, `s.is_empty()` | |
| `s.contains(value)` | Whether the value is there |
| `s.find(value)` | The equal value in the set, as an `Option` |
| `s.contains_all(other)` | Whether all values of another set are in this one |
| `s.insert(value)` | Returns false, and changes nothing, if it is there already |
| `s.remove(value)` | Returns whether it was there |
| `s.retain(keep)` | Keeps the values for which `keep(value)` is true |
| `s.clear()`, `s.reserve(additional)`, `Set<T>::Value` | As for `Vec` |

```cpp
collections::Set<core::Str> seen;
for (core::Str name : {core::Str("ann"), core::Str("bob"), core::Str("ann")})
    if (!seen.insert(name))
        io::println("{} is there twice", name);
```

```text
ann is there twice
```

Two sets are equal if they have the same values, in any order. This is also true for a `Map`.

## See also

- [`algo`](../algo/README.md): sorting, searching and transforming lists
- [`core`](../core/README.md): `Span`, `Option` and `Hasher`
- [`text`](../text/README.md): `String`, which is for text what `Vec` is for other elements
