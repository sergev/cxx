# sync

Sharing data between threads: values that only one thread uses at a time, numbers that change in one
step, and objects with owners in several threads.

```toml
[dependencies]
sync = "0.1"
```

```cpp
import core;
import io;
import sync;
import thread;

int main() {
    sync::Atomic<int> next;
    sync::Mutex<int> sum;
    thread::parallel(4, [&](core::usize) {
        for (int n; (n = next.add(1)) <= 100;)
            *sum.lock() += n;
    });
    io::println("{}", *sum.lock());
}
```

```text
5050
```

## Overview

| Type | Use it for |
|---|---|
| [`Mutex<T>`](#mutext) | A value that several threads change |
| [`Condition`](#condition) | Waiting until such a value has changed |
| [`Arc<T>`](#arct) | An object that lives as long as any thread uses it |
| [`Atomic<T>`](#atomict) | A single number or flag |

Different threads may use different objects at the same time, and may all read the same one. As soon
as one of them changes it, all need one of these types. The package [`thread`](../thread/README.md)
starts threads.

## `Mutex<T>`

A value together with its lock. So nobody can use the value and forget to lock.

| Call | Result |
|---|---|
| `Mutex<T>()`, `Mutex<T>(value)` | |
| `m.lock()` | Waits until no other thread has the value, and returns a `Guard` |
| `m.try_lock()` | Does not wait. An `Option` with a `Guard` |
| `m.unshared()` | The value without a lock, for when no other thread can have the `Mutex` |

A `Guard<T>` is the permission to use the value, with `*g` and `g->member`. Other threads wait until
it is destroyed:

```cpp
sync::Mutex<collections::Vec<int>> numbers;
numbers.lock()->push(1);                          // locked until the end of the line
{
    auto guard = numbers.lock();                  // locked until the end of the block
    guard->push(2);
    guard->push(3);
}
io::println("{}", *numbers.lock());
```

```text
[1, 2, 3]
```

A thread that locks the same `Mutex` twice waits forever. So do two threads that each have one
`Mutex` and want the other's: always lock several in the same order.

## `Condition`

Lets threads wait until another one has changed the value of a `Mutex`.

| Call | Result |
|---|---|
| `c.wait(guard, is_ready)` | Waits until `is_ready(value)` is true. Others can use the value meanwhile |
| `c.wait_for(guard, limit, is_ready)` | At most so long. Returns the last result of the function |
| `c.wake_one()`, `c.wake_all()` | Lets one or all check again. Call it after changing the value |

```cpp
sync::Mutex<int> ready(0);
sync::Condition changed;
auto worker = thread::spawn([&] {
    *ready.lock() = 42;
    changed.wake_one();
});
auto guard = ready.lock();
changed.wait(guard, [](int value) { return value != 0; });
io::println("{}", *guard);
```

```text
42
```

## `Arc<T>`

Shares the ownership of an object, like [`alloc::Rc`](../alloc/README.md#rct), but the owners may be
in different threads. Copying an `Arc` adds an owner. The last one destroys the object.

Only the number of owners is safe. If threads change the object, use an `Arc<Mutex<T>>`.

| Call | Result |
|---|---|
| `Arc<T>::make(args...)` | A new object with one owner |
| `*a`, `a->member` | The object. Panics if the `Arc` was moved away |
| `a.is_empty()` | Whether it was moved away |
| `a.owner_count()` | Other threads may change it at any time |
| `a.weak()` | A `Weak<T>`, which does not keep the object alive |
| `w.upgrade()` | An `Option` with an `Arc`, if the object of the `Weak` still exists |
| `is_same(a, b)` | Whether both share one object |

```cpp
auto total = sync::Arc<sync::Mutex<int>>::make();
auto worker = thread::spawn([total] { *total->lock() += 5; });
worker.join();
io::println("{}", *total->lock());
```

```text
5
```

## `Atomic<T>`

A value that changes in one step: a number, a pointer, a `bool`, or another type of 1, 2, 4 or 8
bytes without destructor.

| Call | Result |
|---|---|
| `a.load()`, `a.store(value)` | Reads it; writes it |
| `a.exchange(value)` | Stores a value and returns the old one |
| `a.add(n)`, `a.subtract(n)` | Changes a number and **returns the old one** |
| `a.bit_and(n)`, `a.bit_or(n)`, `a.bit_xor(n)` | The same for bits |
| `a.update(f)` | Replaces the value by `f(value)`, and returns the old one. `f` may be called several times |
| `a.compare_exchange(expected, value)` | Stores only if the value is the expected one. Otherwise copies it to `expected`, and returns false |

For `Atomic<u32>` there is also waiting:

| Call | Result |
|---|---|
| `a.wait(expected)` | Waits while the value is the expected one |
| `a.wait_for(expected, limit)` | At most so long. Returns whether the value has changed |
| `a.wake_one()`, `a.wake_all()` | To be called after changing it |

Most functions have an `Order` as their last argument. Without it, it is `sequential`, which is
always correct. `relaxed`, `acquire`, `release` and `acquire_release` can be faster, and are for
those who know them from other languages.

## See also

- [`thread`](../thread/README.md): starting threads
- [`time`](../time/README.md): `Duration` for limits
