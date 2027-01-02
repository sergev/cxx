# thread

Starting threads and waiting for them, and a pool of threads for many functions.

```toml
[dependencies]
thread = "0.1"
```

```cpp
import io;
import thread;

int main() {
    int numbers[] = {1, 2, 3, 4};
    auto sum = thread::spawn([&] {
        int result = 0;
        for (int n : numbers)
            result += n;
        return result;
    });
    io::println("{}", sum.join());
}
```

```text
10
```

## Overview

| Call | Result |
|---|---|
| `spawn(f)` | Calls `f()` in a new thread, and returns a `Thread`. Panics if the system allows no more |
| `try_spawn(f, options)` | The same, but returns a `Result` with a `sys::Error` |
| `parallel(count, f)` | Calls `f(0)` to `f(count - 1)`, each in its own thread, and waits for all |
| `processor_count()` | How many threads can really run at the same time |
| [`Pool`](#pool) | A few threads that call many functions |
| `id()` | The number of the current thread, never 0 |
| `yield()` | Lets another thread run |

`Options` has one member, the `stack_size` in bytes. It is normally 2 MiB, and only the part that is
needed uses memory.

## `Thread<R>`

`R` is what the function returns, which may be `void`.

| Call | Result |
|---|---|
| `t.join()` | Waits for the end, and returns the result. Panics if called twice |
| `t.is_finished()` | Whether `join` would return at once |

The destructor waits too. So the function may use all variables that were created before the
`Thread`. What the function itself owns, such as a connection, is destroyed when it has ended, and
not only after `join`.

## `Pool`

Calls functions in a limited number of threads, in the order in which they come. Starting a thread
takes much longer than giving a function to one that is there.

| Call | Result |
|---|---|
| `Pool()` | With a thread for each processor |
| `Pool(threads, options)` | With at most so many. Panics if it is 0. The `options` are as above |
| `p.spawn(f)` | Calls `f()` as soon as a thread is free, and returns a `Task` |
| `p.add(f)` | The same for a function without a result, if nobody waits for just this one |
| `p.parallel(count, f)` | Calls `f(0)` to `f(count - 1)`, and waits for all. The current thread helps |
| `p.wait()` | Waits until no function is left. Panics if a function of this pool calls it |
| `p.size()` | The largest number of threads |

```cpp
thread::Pool pool(4);
auto sum = pool.spawn([] { return 2 + 3; });
auto product = pool.spawn([] { return 2 * 3; });
io::println("{} {}", sum.join(), product.join());

int squares[5];
pool.parallel(5, [&](core::usize i) { squares[i] = int(i * i); });
io::println("{}", core::Span<const int>(squares));
```

```text
5 6
[0, 1, 4, 9, 16]
```

- Threads are started when they are needed. Calls panic if the system does not allow even one; with
  less than wanted, the pool goes on.
- The destructor waits for all functions. So they may use variables that were created before the
  `Pool`.
- Functions may give more functions to their own pool.

A `Task<R>` is what `spawn` returns. `R` is what the function returns.

| Call | Result |
|---|---|
| `t.join()` | Waits for the end of the function, and returns its result. Panics if called twice |
| `t.is_finished()` | Whether `join` would return at once |

- The destructor waits too. Use `add` if the function need not end soon.
- If no thread has begun with the function, `join` calls it in the current thread. So functions in a
  pool can wait for others there, even if the pool has only one thread.
- Do not call `join` while you have a lock that the function needs.

## Rules

- Threads that change the same data need the types of [`sync`](../sync/README.md).
- A panic in any thread ends the whole program.
- To stop a thread early, let it look at a `sync::Atomic<bool>` from time to time.
- A `thread_local` variable exists once in every thread. It is destroyed when the thread ends,
  before `join` returns.

`Pool::parallel` shares work evenly. To do the same with something that each thread keeps, such as a
connection, let each one take the next piece when it is ready for more:

```cpp
sync::Atomic<core::u32> next, found;
thread::parallel(thread::processor_count(), [&](core::usize) {
    for (core::u32 n; (n = next.add(1)) < 1000;)
        if (n % 7 == 0)
            found.add(1);
});
io::println("{}", found.load());
```

```text
143
```

## See also

- [`sync`](../sync/README.md): `Mutex`, `Channel`, `Atomic` and `Arc`
- [`process`](../process/README.md): other programs
