# algo

Loops that you need not write: sorting, searching, sums, and ranges made from other ranges. Nothing
here uses the heap.

```toml
[dependencies]
algo = "0.1"
```

```cpp
import algo;
import collections;
import core;
import io;

struct Player {
    core::Str name;
    int score;
};

int main() {
    collections::Vec<Player> players{{"Ann", 12}, {"Bob", 31}, {"Cid", 7}};
    algo::sort(players, [](const Player& a, const Player& b) { return a.score > b.score; });
    for (auto [i, player] : algo::enumerate(algo::take(players, 2)))
        io::println("{}. {} {}", i + 1, player.name, player.score);
    io::println("total: {}", algo::sum(algo::map(players, [](const Player& p) { return p.score; })));
}
```

```text
1. Bob 31
2. Ann 12
total: 50
```

## Overview

| Group | Functions |
|---|---|
| [Ranges from ranges](#ranges-from-ranges) | `numbers`, `map`, `filter`, `enumerate`, `zip`, `take`, `skip`, `reversed` |
| [One result](#one-result) | `sum`, `count`, `any`, `all`, `contains`, `find_if`, `smallest`, `fold`, `collect` |
| [Sorting](#sorting) | `sort`, `stable_sort`, `sort_by_key`, `is_sorted` |
| [Searching in sorted elements](#searching-in-sorted-elements) | `binary_search`, `lower_bound`, `upper_bound`, `partition_point` |
| [Changing elements](#changing-elements) | `fill`, `copy`, `reverse`, `rotate`, `unique` |

There are two kinds of arguments:

- A **range** is everything that a range-for accepts: arrays, containers, `Span`, `Str`, and what
  functions such as `map` return. The concept is `Range`.
- Functions that change the order, or search in sorted elements, need elements next to each other in
  memory: arrays, `Vec`, and everything else that converts to `Span`. The concept is `Contiguous`.

## Ranges from ranges

These do their work only when a loop goes through them, and make no copies. So
`take(filter(...), 3)` stops after the third match.

| Call | Elements |
|---|---|
| `numbers(end)`, `numbers(start, end)` | The integers up to, but not including, `end` |
| `map(range, f)` | `f(element)` for each |
| `filter(range, condition)` | Those for which the condition is true |
| `enumerate(range)` | Each with its `index`, from 0: `for (auto [i, x] : enumerate(v))` |
| `zip(a, b)` | The elements of two ranges side by side, as long as both have one |
| `take(range, count)` | The first `count`, or all if there are fewer |
| `skip(range, count)` | All after the first `count` |
| `reversed(range)` | From the last to the first. Needs an index, as arrays and `Vec` have |

A variable is used by reference, and must live as long as the result. A temporary is moved into it.

```cpp
int numbers[] = {5, 8, 13, 21, 34};
auto odd = algo::filter(numbers, [](int n) { return n % 2 == 1; });
for (int n : algo::map(odd, [](int n) { return n * 10; }))
    io::print("{} ", n);
for (auto [a, b] : algo::zip(numbers, algo::skip(numbers, 1)))
    io::print("{} ", b - a);
for (int i : algo::reversed(numbers))
    io::print("{} ", i);
```

```text
50 130 210 3 5 8 13 34 21 13 8 5
```

## One result

| Call | Result |
|---|---|
| `sum(range)` | The sum. 0 if there are no elements |
| `count(range)`, `count_if(range, condition)` | How many elements; how many for which the condition is true |
| `any(range, condition)`, `all(range, condition)` | Whether it is true for at least one, or for all. They stop when they know |
| `contains(range, value)` | Whether an element is equal to the value |
| `position_of(range, value)`, `position_if(range, condition)` | An `Option` with the number of the first match |
| `find_if(range, condition)` | An `Option` with the first match. A reference, if the range has them |
| `smallest(range)`, `largest(range)` | An `Option` with a copy; the first one if several are equal |
| `equal(a, b)` | Whether both have equal elements in the same order |
| `compare(a, b)` | As `<=>`, in the order of a dictionary |
| `fold(range, start, f)` | Applies `result = f(result, element)` to each element |
| `collect<C>(range)` | A new container `C` with all elements. It needs `push` or `insert` |

```cpp
auto squares = algo::collect<collections::Vec<int>>(
    algo::map(algo::numbers(1, 6), [](int n) { return n * n; }));
io::println("{} {} {}", squares, algo::largest(squares), algo::position_of(squares, 9));
int product = algo::fold(squares, 1, [](int a, int b) { return a * b; });
io::println("{} {}", product, algo::any(squares, [](int n) { return n > 20; }));
```

```text
[1, 4, 9, 16, 25] 25 2
14400 true
```

## Sorting

| Call | Result |
|---|---|
| `sort(elements)` | The smallest first. Equal elements may change places |
| `stable_sort(elements)` | Keeps the order of equal elements. Slower |
| `sort_by_key(elements, key)` | By a property, such as `[](const Person& p) { return p.age; }`. Keeps the order of those where it is equal |
| `is_sorted(elements)` | Whether they are in order |

`sort`, `stable_sort` and `is_sorted` can have a function `less(a, b)` as their last argument. It
tells whether `a` comes before `b`. Without it, this is `a < b`, which is the type `Less`. The same
is true for `smallest`, `largest` and the functions in the next section.

The time of `sort` grows with n log n, whatever the elements are.

## Searching in sorted elements

These take time in proportion to the logarithm of the size. The elements must be sorted in the same
order, otherwise the result is meaningless.

| Call | Result |
|---|---|
| `binary_search(sorted, value)` | An `Option` with the index of the value; of the first one, if there are several |
| `lower_bound(sorted, value)` | The index of the first element that is not less |
| `upper_bound(sorted, value)` | The index of the first element that is greater |
| `partition_point(elements, condition)` | How many elements at the start fulfil the condition. All others must not |

```cpp
int years[] = {1972, 1985, 1985, 2011};
auto first = algo::lower_bound(years, 1985);
auto end = algo::upper_bound(years, 1985);
io::println("{} {} {}", algo::binary_search(years, 2011), algo::binary_search(years, 2000), end - first);
```

```text
3 none 2
```

## Changing elements

| Call | Result |
|---|---|
| `fill(elements, value)` | Assigns the value to all |
| `copy(from, to)` | Copies to other elements. Panics if the sizes differ |
| `reverse(elements)` | Turns the order around |
| `rotate(elements, middle)` | Exchanges the part before index `middle` with the rest. Panics if out of range |
| `unique(elements)` | Moves each element that differs from the one before it to the front. Returns how many there are |

`unique` uses `==`, which is the type `Equal`, or a function `equal(a, b)` as its last argument. To
remove all duplicates, sort first and then cut off the rest:

```cpp
collections::Vec<int> v{3, 1, 3, 2, 1};
algo::sort(v);
v.truncate(algo::unique(v));
io::println("{}", v);
```

```text
[1, 2, 3]
```

## For generic code

| Name | What it is |
|---|---|
| `Range`, `Contiguous`, `Indexable` | The concepts for arguments; `Indexable` is for `reversed` |
| `ItemOf<R>` | What a loop over the range gives, often a reference |
| `ElementOf<C>` | The type of the elements of something contiguous |
| `IteratorOf<R>`, `EndOf<R>` | The types of its iterators |
| `begin_of(range)`, `end_of(range)` | The iterators, also for arrays |

The ranges have types of their own: `Numbers`, `Mapped`, `Filtered`, `Enumerated`, `Zipped`,
`Taken`, `Skipped` and `Reversed`, some of them with the end `End`. Normally `auto` is enough. The
elements of `enumerate` are `Numbered`, with the members `index` and `value`, and those of `zip` are
`Pair`, with `first` and `second`.

## See also

- [`collections`](../collections/README.md): `Vec`, which most of this is used with
- [`core`](../core/README.md): `Span` and `Option`
