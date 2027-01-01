# random

Random numbers: fast ones for games, tests and simulations, and unpredictable ones for secrets.

```toml
[dependencies]
random = "0.1"
```

```cpp
import io;
import random;

int main() {
    auto dice = random::Generator::create();
    int points = dice.in_range(1, 7);
    io::println("{}", points >= 1 && points <= 6);
}
```

```text
true
```

## Overview

| Type | Use it for |
|---|---|
| [`Generator`](#generator) | Everything except secrets. Fast |
| [`Secure`](#secure) | Passwords, keys and the like. Nobody can predict it |

Both have the functions of [`Source`](#source).

## `Source`

| Call | Result |
|---|---|
| `s.in_range(start, end)` | An integer up to, but not including, `end`. Panics if the range is empty |
| `s.below(limit)` | A `u64` from 0 up to, but not including, `limit`. Panics if that is 0 |
| `s.real()` | An `f64` from 0 up to, but not including, 1 |
| `s.chance(probability)` | True with this probability: always for 1, never for 0 |
| `s.shuffle(elements)` | Brings an array or a `Vec` into a random order |
| `s.choose(elements)` | An `Option` with a reference to one of them |
| `s.fill(buffer)` | Fills bytes |
| `s.next()` | 64 random bits. Each type has its own |

All results are equally likely, without the small errors of `next() % n`.

## `Generator`

| Call | Result |
|---|---|
| `Generator::create()` | Starts with random bits from the system |
| `Generator(seed)` | The same seed gives the same numbers, on every system |
| `g.next()` | 64 random bits |
| `g.split()` | Another generator with different numbers, for example for another thread |

Use a seed if a test or a simulation must be repeated:

```cpp
random::Generator a(7), b(7);
io::println("{}", a.next() == b.next());
```

```text
true
```

Whoever sees enough of its numbers can calculate the next ones, so never use it for secrets.

## `Secure`

`Secure()` asks the system for every number, which is much slower. It has `next()` and
`fill(buffer)` of its own.

```cpp
constexpr core::Str characters = "abcdefghijkmnpqrstuvwxyz23456789";
random::Secure secure;
text::String password;
for (int i = 0; i < 16; i++)
    password.push(characters[secure.below(characters.size())]);
```

## See also

- [`crypto`](../crypto/README.md): keys and encryption
- [`algo`](../algo/README.md): the opposite of `shuffle`
