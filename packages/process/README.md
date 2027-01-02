# process

Starting and controlling other programs, and signals such as Ctrl-C. There is no shell in between,
so arguments may contain any characters without quotes.

```toml
[dependencies]
process = "0.1"
```

```cpp
import io;
import process;

int main() {
    auto result = process::Command("echo").arguments({"a  b", "$HOME"}).capture();
    if (!result) {
        io::eprintln("cannot start it: {}", result.error());
        return 1;
    }
    io::print("{}", *result->output_text());
    return result->status.shell_code();
}
```

```text
a  b $HOME
```

## Overview

| Name | What it is |
|---|---|
| [`Command`](#command) | Describes how to start a program |
| [`Stream`](#stream) | Where its input comes from, and its output goes to |
| [`Status`](#status) | How it ended |
| [`Output`](#output) | What it wrote, and how it ended |
| [`Child`](#child) | A program that is still running |
| [`PipeReader`, `PipeWriter`](#pipereader-and-pipewriter) | Talking to it |
| [`Signals`](#signals) | Waits for Ctrl-C and other wishes that this program should end |
| `find_program(name)` | Looks for a program in `PATH`: an `Option` with its path |

## `Command`

Describe the program first. These functions return the `Command`, so they can follow each other. The
name is looked up in `PATH`, unless it contains a `/`.

| Describe | |
|---|---|
| `Command(program)` | |
| `c.argument(text)`, `c.arguments(list)` | Adds one or several |
| `c.directory(path)` | The current directory of the program |
| `c.variable(name, value)`, `c.remove_variable(name)` | Changes its environment |
| `c.clear_variables()` | Starts with an empty environment |
| `c.input(stream)`, `c.output(stream)`, `c.error(stream)` | Its standard streams. Normally those of this program |

Then start it. All return an `io::Result`, which fails with "file not found" if there is no such
program.

| Start | |
|---|---|
| `c.run()` | Waits for the end, and returns the `Status` |
| `c.capture()`, `c.capture(input)` | Collects what it writes, and returns the `Output` |
| `c.start()` | Does not wait. Returns a `Child` |
| `c.replace()` | Runs it in place of this program. Returns only an error |

A program that ends with a status other than 0 is no error here. Ask the `Status`.

```cpp
auto sorted = process::Command("sort").variable("LC_ALL", "C").capture("b\nc\na\n");
io::print("{}", *sorted->output_text());
auto status = process::Command("sh").arguments({"-c", "exit 3"}).run();
io::println("{}", *status);
```

```text
a
b
c
exit status 3
```

## `Stream`

| Call | Where it leads |
|---|---|
| `Stream::inherit()` | To the same place as for this program |
| `Stream::none()` | Nowhere. Reading finds the end at once |
| `Stream::pipe()` | To this program, through the `Child` |
| `Stream::to(handle)` | To an open file, such as `file.handle()` |
| `Stream::same_as_output()` | Only for errors: to the same place as the output |

## `Status`

| Call | Result |
|---|---|
| `s.is_success()` | Whether the program ended by itself with status 0 |
| `s.code()` | An `Option` with its exit status, from 0 to 255 |
| `s.signal()` | An `Option` with the signal that killed it |
| `s.shell_code()` | One number for both, as in a shell: the exit status, or 128 plus the signal |

`{}` prints it as `exit status 3` or `signal 9`.

## `Output`

The members are the `status`, and the bytes `output` and `error`. `output_text()` and `error_text()`
return them as a `String`, and fail if they are not UTF-8.

## `Child`

| Member | |
|---|---|
| `c.input`, `c.output`, `c.error` | An `Option` for each, with the pipe if the `Command` asked for it |
| `c.wait()` | Closes the input, waits for the end, and returns the `Status` |
| `c.try_wait()` | Does not wait. An `Option`, with nothing if the program is still running |
| `c.terminate()` | Asks the program to end. It may save its work first, or refuse |
| `c.kill()` | Ends it at once |
| `c.id()` | The number that the system gave it |

Read the pipes up to their end before `wait()`: a program stops when they are full. If a `Child` is
destroyed without `wait()`, the program goes on.

```cpp
using process::Stream;
auto child = process::Command("cat").input(Stream::pipe()).output(Stream::pipe()).start();
(void)child->input->write_text("through a pipe");
child->input.reset();                             // the end of its input
io::println("{}", *child->output->read_text());
io::println("{}", *child->wait());
```

```text
through a pipe
exit status 0
```

## `PipeReader` and `PipeWriter`

One is an `io::Reader` with `read`, the other an `io::Writer` with `write`, so everything from
[`io`](../io/README.md) works with them. The other program sees the end when the `PipeWriter` is
destroyed. Writing fails with "broken pipe" if nobody reads any more. Both have a `handle()` for
functions of `sys`.

## `Signals`

Normally Ctrl-C ends a program at once. With an object of this type, the program decides itself what
to do: save the work, remove temporary files, or tell its clients.

| Call | Result |
|---|---|
| `Signals::create(list)` | From now on, these signals do not end the program. An `io::Result` |
| `s.wait()` | Waits for the next one, also if it came before. An `Option` with the `Signal` |
| `s.wait_for(limit)` | At most so long. Returns nothing then |
| `s.try_wait()` | Does not wait |
| `s.shut_down()` | `wait` returns nothing from now on. For another thread |
| `shell_code(signal)` | What the program should return if it ends because of the signal, such as 130 |

| `Signal` | When it comes |
|---|---|
| `interrupt` | Ctrl-C |
| `terminate` | Another program asks this one to end, for example with `Child::terminate` or `kill` |
| `hang_up` | The window of the terminal was closed |
| `resize` | The window has another size now: see [`io::terminal_size`](../io/README.md#the-terminal) |

A server waits in a thread of its own, and then tells the others:

```cpp
using process::Signal;
auto signals = *process::Signals::create({Signal::interrupt, Signal::terminate});
sync::Atomic<bool> stop;
auto watcher = thread::spawn([&] {
    if (signals.wait())
        stop.store(true);
});
// Work until the end, or until `stop` is true.
signals.shut_down();                              // so that the watcher ends
watcher.join();
io::println("stopped by a signal: {}", stop.load());
```

```text
stopped by a signal: false
```

- The destructor makes the signals do again what they did before. Do this after the first Ctrl-C if
  ending can take long: then a second one ends the program at once.
- Each signal can be in only one object at a time. Otherwise `create` panics.
- A signal that comes several times before `wait` counts once.
- If a signal is ignored when the program starts, as with `nohup`, it stays ignored and never comes.
- Programs that this one starts do not inherit any of this. Ctrl-C reaches them too, and ends them.

## See also

- [`env`](../env/README.md): arguments and variables of this program
- [`thread`](../thread/README.md): reading two pipes at once
