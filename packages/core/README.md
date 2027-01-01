# core

Basic types that need neither the heap nor the operating system: values that may be absent, results
that may be errors, views of text and lists, number types and concepts. Every other package uses it.

```toml
[dependencies]
core = "0.1"
```

```cpp
import core;
import io;

enum class Problem { odd };

core::Result<int, Problem> half(int n) {
    if (n % 2 != 0)
        return Problem::odd;
    return n / 2;
}

int main() {
    for (int n : {8, 7}) {
        if (auto result = half(n))
            io::println("half of {} is {}", n, *result);
        else
            io::println("{} is odd", n);
    }
}
```

```text
half of 8 is 4
7 is odd
```

## Overview

| Name | What it is |
|---|---|
| [`Option<T>`](#optiont) | A value that may be absent |
| [`Result<T, E>`](#resultt-e) | A value, or the error that prevented it |
| [`Str`](#str) | A view of text |
| [`Span<T>`](#spant) | A view of a list |
| [`FunctionRef<R(Args...)>`](#functionrefrargs) | Any function, as a parameter |
| [Numbers](#numbers) | `i32`, `u8`, `f64`, `usize` and so on |
| [Values](#values) | `move`, `swap`, `clone`, `min`, `max` |
| [Panics](#panics) | `panic`, `check`, `Location` |
| [`Hasher`](#hasher) | Turning values into numbers, for keys |
| [Concepts](#concepts) and [types from types](#types-from-types) | For templates |

Two kinds of failure are kept apart. What correct code can meet, such as a missing file, is a
`Result`. A mistake in the program, such as a wrong index, is a panic, which stops it.

## `Option<T>`

Either a value or nothing. `T` may be a reference: then the `Option` is a pointer that cannot be
used by accident when it is null.

| Call | Result |
|---|---|
| `Option<T>()`, `none` | Nothing. `none` converts to every `Option`; its type is `None` |
| `Option(value)` | The value. It also converts by itself, so `return value;` is enough |
| `if (o)` | Whether there is a value |
| `*o`, `o->member` | The value. Panics if there is none |
| `o.value()` | The same, but the panic names the place of the call |
| `o.value_or(other)` | The value, or `other` |
| `o.map(f)` | An `Option` with `f(value)`, or nothing |
| `o.and_then(f)` | The same for an `f` that returns an `Option` itself |
| `o.emplace(args...)` | Replaces the value with one made from `args`. Not for references |
| `o.take()` | Returns the value as an `Option`, and leaves nothing |
| `o.reset()` | Removes the value |
| `o.clone()` | A copy, for values that need `clone()` themselves |
| `o == none`, `o == value`, `o == other` | |
| `Option<T>::Value` | The type `T` |

```cpp
core::Option<int> width = 80;
core::Option<int> height;
auto area = width.and_then([&](int w) { return height.map([&](int h) { return w * h; }); });
io::println("{} {} {}", *width, height.value_or(25), area);
```

```text
80 25 none
```

## `Result<T, E>`

Either a value or an error. Both convert by themselves, so a function just returns one or the other.
`T` may be a reference or `void`. Ignoring a `Result` gives a warning.

| Call | Result |
|---|---|
| `if (r)` | Whether there is a value |
| `*r`, `r->member`, `r.value()` | The value. Panics if there is an error |
| `r.error()` | The error. Panics if there is a value |
| `r.value_or(other)` | The value, or `other` |
| `r.ok()` | An `Option` with the value, without the reason of a failure |
| `r.map(f)` | A `Result` with `f(value)`, or the same error |
| `r.map_error(f)` | The same value, or `f(error)`. Converts an error of one package into another |
| `Result<void, E>()`, `return {};` | Success without a value |
| `Result<T, E>::Value`, `Result<T, E>::Error` | The types `T` and `E` |

To pass an error on, return it:

```cpp
import core;
import text;

core::Result<int, text::ParseError> add(core::Str a, core::Str b) {
    auto x = text::parse<int>(a);
    if (!x)
        return x.error();
    auto y = text::parse<int>(b);
    if (!y)
        return y.error();
    return *x + *y;
}
```

If the error owns memory, `return x.error();` clones it.

## `Str`

A view of UTF-8 text: a pointer and a size in bytes. It does not own the text, which must live
longer. A string literal converts to `Str`, and so does a `text::String`. Take a `Str` as the
parameter of every function that reads text.

| Call | Result |
|---|---|
| `s.size()`, `s.is_empty()` | The size is in bytes, not in characters |
| `s[index]` | A byte. Panics if the index is out of range |
| `s.slice(start, end)`, `s.slice_from(start)` | A part, without `end`. Panics if out of range |
| `s.data()` | A pointer to the first byte. There is no zero byte at the end |
| `a == b`, `a < b` | In the order of the character codes |
| `Str::from_c(text)` | From text that ends with a zero byte, as in C |
| `bytes_of(s)` | A `Span<const u8>` of the same bytes |

```cpp
core::Str path = "src/main.cpp";
io::println("{} {} {}", path.size(), path.slice(4, 8), path.slice_from(9));
```

```text
12 main cpp
```

Searching, splitting and characters are in [`text`](../text/README.md).

## `Span<T>`

A view of values that lie next to each other. It does not own them. Arrays, `Vec` and other
containers with `data()` and `size()` convert to it. `Span<const T>` only reads the values.

| Call | Result |
|---|---|
| `Span(array)`, `Span(container)`, `Span(pointer, size)` | |
| `s.size()`, `s.is_empty()`, `s.data()` | |
| `s[index]` | A reference to an element. Panics if the index is out of range |
| `s.slice(start, end)`, `s.slice_from(start)` | A part, without `end`. Panics if out of range |
| `a == b` | Whether the elements are equal |
| `Span<T>::Value` | The type `T` |

```cpp
import core;
import io;

int sum(core::Span<const int> numbers) {
    int result = 0;
    for (int n : numbers)
        result += n;
    return result;
}

int main() {
    int numbers[] = {1, 2, 3, 4};
    io::println("{} {}", sum(numbers), sum(core::Span(numbers).slice(1, 3)));
}
```

```text
10 5
```

## `FunctionRef<R(Args...)>`

Any function or lambda with these parameters and this result. It lets a function take a lambda
without being a template. It only refers to the function, so use it for parameters, and do not store
it.

```cpp
import core;
import io;

void repeat(int count, core::FunctionRef<void(int)> f) {
    for (int i = 0; i < count; i++)
        f(i);
}

int main() {
    int sum = 0;
    repeat(4, [&](int i) { sum += i; });
    io::println("{}", sum);
}
```

```text
6
```

## Numbers

| Name | Type |
|---|---|
| `i8`, `i16`, `i32`, `i64`, `i128` | Integers with a sign, and so many bits |
| `u8`, `u16`, `u32`, `u64`, `u128` | The same without a sign |
| `usize`, `isize` | Sizes and indexes; differences of pointers |
| `f32`, `f64` | Floating-point numbers |
| `max_of<T>`, `min_of<T>` | The limits of an integer type |

Calculations that notice an overflow are in [`math`](../math/README.md).

## Values

| Call | Result |
|---|---|
| `move(value)` | Lets the receiver take over what the value owns |
| `forward<T>(value)` | Passes a parameter `T&&` of a template on as it came |
| `clone(value)` | A copy: `value.clone()` if there is such a function, otherwise an ordinary one |
| `swap(a, b)` | Exchanges two values |
| `exchange(place, value)` | Stores a new value and returns the old one |
| `min(a, b)`, `max(a, b)` | The smaller or larger of two values |

`a <=> b` has the type `Ordering`, or `PartialOrdering` for floating-point numbers.

## Panics

A panic stops the program because of a mistake in it. It prints the message and the place.
Destructors do not run.

| Call | Result |
|---|---|
| `panic(message)` | Stops the program |
| `check(condition, message)` | The same if the condition is false |
| `panic_index(index, size, at)` | Panics with a message about a wrong index |
| `set_panic_handler(handler)` | Sets the function that prints the message, and returns the old one |

The handler is a `PanicHandler` and must not return. The package `sys` has installed one.

`Location` is a place in the source, with the members `file`, `line` and `function`. As a default
argument, `Location::here()` is the place of the call. So a panic can name the mistake of the
caller:

```cpp
import core;

int percent(int part, int whole, core::Location at = core::Location::here()) {
    core::check(whole != 0, "the whole must not be 0", at);
    return 100 * part / whole;
}
```

## `Hasher`

Turns a value into a number, as hash tables need it. Define `hash_to` next to a type of your own,
and it can be a key:

```cpp
import core;

struct Point {
    int x, y;
};
void hash_to(core::Hasher& hasher, const Point& p) {
    hasher.add(p.x).add(p.y);
}
```

| Call | Result |
|---|---|
| `hasher.add(value)` | Adds the next part. Returns the hasher |
| `hasher.add_bytes(bytes)` | Adds bytes |
| `hasher.finish()` | The hash of everything that was added |
| `hash_of(value)` | The hash of one value |
| `Hashable<T>` | The concept of types that `add` accepts: text, integers, characters, `bool`, enums, pointers, and types with `hash_to` |

The numbers can change with the version of this package, so do not store them. They are no
protection against anybody; for that see [`crypto`](../crypto/README.md).

## Concepts

| Concept | True for |
|---|---|
| `Integer`, `SignedInteger`, `UnsignedInteger` | Integers, but not `bool` or characters |
| `Float`, `Number` | `f32` and `f64`; those and integers |
| `Bool`, `Character` | `bool`; `char` and its relatives |
| `Enum`, `Pointer`, `Reference`, `Void` | |
| `Same<A, B>`, `DerivedFrom<T, Base>` | |
| `ConvertibleTo<From, To>`, `ConstructibleFrom<T, Args...>` | |
| `Copyable`, `Movable` | Types that can be constructed and assigned in this way |
| `TriviallyCopyable`, `TriviallyDestructible` | Types that can be copied as bytes; that need no destructor |
| `Cloneable` | Types that `clone` can copy |
| `Equatable<A, B>`, `Ordered<A, B>` | Types with `==`; with `<=>`. `B` is `A` if it is left out |
| `Callable<F, Args...>` | Functions that accept these arguments |

```cpp
import core;

template <core::Integer T>
constexpr bool is_even(T n) {
    return n % 2 == 0;
}
static_assert(is_even(4) && !is_even(7u));
```

## Types from types

| Name | Type |
|---|---|
| `RemoveReference<T>`, `RemoveConst<T>` | `T` without reference; without const |
| `Plain<T>` | Without both: what one would store |
| `Decay<T>` | What a parameter by value would have |
| `Conditional<condition, A, B>` | `A` if the condition is true, otherwise `B` |
| `MakeUnsigned<T>`, `MakeSigned<T>` | The integer type of the same size |
| `CallResult<F, Args...>` | What a function returns for these arguments |
| `Identity<T>` | `T`. As a parameter, it stops the compiler from deducing `T` from it |
| `declared<T>()` | A value of type `T`, only for use inside `decltype` and `requires` |

`ConditionalType` and `IdentityType` have the member `Type` and are the means behind two of these.

## Namespace `std`

The compiler needs some types in the namespace `std`, such as `std::initializer_list` for
`{1, 2, 3}`, `std::strong_ordering` for `<=>`, and `std::coroutine_handle`. This package defines
them, and nothing else there.

## See also

- [`alloc`](../alloc/README.md): objects on the heap
- [`text`](../text/README.md): text that can grow
- [`collections`](../collections/README.md): lists and tables that can grow
