# thread

Starting threads and waiting for them.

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

## Rules

- Threads that change the same data need the types of [`sync`](../sync/README.md).
- A panic in any thread ends the whole program.
- To stop a thread early, let it look at a `sync::Atomic<bool>` from time to time.
- A `thread_local` variable exists once in every thread. It is destroyed when the thread ends,
  before `join` returns.

To share work evenly, let each thread take the next piece when it is ready for more:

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

- [`sync`](../sync/README.md): `Mutex`, `Atomic` and `Arc`
- [`process`](../process/README.md): other programs
