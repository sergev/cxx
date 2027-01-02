# alloc

The heap, and types that own objects on it. Lists and text on the heap are in
[`collections`](../collections/README.md) and [`text`](../text/README.md); most programs need this
package only for `Box` and `Rc`.

```toml
[dependencies]
alloc = "0.1"
```

```cpp
import alloc;
import io;

struct Shape {
    virtual ~Shape() = default;
    virtual double area() const = 0;
};
struct Square : Shape {
    explicit Square(double side) : side(side) {}
    double area() const override { return side * side; }
    double side;
};

int main() {
    alloc::Box<Shape> shape = alloc::Box<Square>::make(3.0);
    io::println("{}", shape->area());
}
```

```text
9.0
```

## Overview

| Name | What it is |
|---|---|
| [`Box<T>`](#boxt) | An object on the heap with one owner |
| [`Rc<T>`](#rct) | An object with several owners in one thread |
| [`Weak<T>`](#weakt) | Refers to the object of an `Rc` without owning it |
| [`Allocator`](#allocator) | A source of memory |

![A Box has one owner; an Rc has several, and Weak does not count](manual/owners.svg)

- All of them destroy the object by themselves, when its last owner is gone.
- The heap keeps some of the memory that it gets back, for the next time: all pieces up to 32 KiB,
  and at most 32 MiB of larger blocks.
- A lack of memory is a panic, except in the interface `Allocator`.
- Owners in several threads need `Arc`, from the package [`sync`](../sync/README.md).

## `Box<T>`

Use it for an object of a derived class, for a type that contains itself, or for a large object that
must not move. A `Box` cannot be copied. Moving it does not move the object, and leaves an empty
`Box` behind.

A `Box<Derived>` converts to `Box<Base>` if `Base` has a virtual destructor.

| Call | Result |
|---|---|
| `Box<T>::make(args...)` | A new object, constructed from `args` |
| `*b`, `b->member` | The object. Panics if the `Box` is empty |
| `b.is_empty()` | Whether the object was moved away |
| `b.leak()` | Gives up the ownership and returns the pointer |
| `Box<T>::from_leaked(pointer)` | Takes the ownership back |

```cpp
import alloc;
import core;
import io;

struct Node {
    int value;
    core::Option<alloc::Box<Node>> next;
};

int main() {
    Node list{1, alloc::Box<Node>::make(2, core::none)};
    io::println("{}", list.value + (*list.next)->value);
}
```

```text
3
```

## `Rc<T>`

Shares the ownership of an object. Copying an `Rc` adds an owner, and does not copy the object. Only
for one thread.

| Call | Result |
|---|---|
| `Rc<T>::make(args...)` | A new object with one owner |
| `Rc(other)` | One more owner of the same object |
| `*r`, `r->member` | The object. Panics if the `Rc` is empty |
| `r.is_empty()` | Whether the `Rc` was moved away |
| `r.owner_count()` | The number of owners |
| `r.weak()` | A `Weak` for the same object |
| `is_same(a, b)` | Whether both share one object |

## `Weak<T>`

Objects that own each other are never destroyed. Use a `Weak` for one of the directions, such as
from a child to its parent.

| Call | Result |
|---|---|
| `Weak<T>()` | Refers to nothing |
| `w.upgrade()` | An `Option` with an `Rc`, if the object still exists |

```cpp
alloc::Weak<int> weak;
{
    auto a = alloc::Rc<int>::make(7);
    auto b = a;
    weak = b.weak();
    io::println("{} owners, {}", a.owner_count(), **weak.upgrade());
}
io::println("{}", bool(weak.upgrade()));
```

```text
2 owners, 7
false
```

## `Allocator`

A source of memory, for code that manages memory itself. Who returns memory must know its size and
alignment.

| Call | Result |
|---|---|
| `heap()` | The `Allocator` that everything uses. Safe for threads |
| `a.allocate(size, align)` | Memory, or null if there is none left |
| `a.resize(memory, old_size, new_size, align)` | Changes the size. The memory may move. Null on failure; then the old memory stays valid |
| `a.release(memory, size, align)` | Returns memory. Null is allowed |

The functions `allocate`, `resize` and `release` of the package do the same with the heap, but panic
if there is no memory.

```cpp
void* memory = alloc::allocate(100, 8);
memory = alloc::resize(memory, 100, 200, 8);
alloc::release(memory, 200, 8);
```

A class that derives from `Allocator` must define `allocate` and `release`. Its `resize` gets new
memory and copies, unless it is defined too.

`new` and `delete` work in every program that contains this package. They use the same heap.

## See also

- [`sync`](../sync/README.md): `Arc`, for owners in several threads
- [`core`](../core/README.md): `Option` and `move`
