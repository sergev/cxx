module sys;

import core;
import :system;

using core::i32, core::usize;

namespace sys {

static constexpr i32 numbers[] = {2, 15, 1, 28};  // the same on all systems
static constexpr usize count = sizeof numbers / sizeof numbers[0];

// A function that handles a signal interrupts a thread at any place, and another thread may release
// the signal at this moment. So the pipes are never closed: their numbers can never mean another
// file.
static constinit Lock changes;
static constinit Pipe pipes[count] = {{{-1}, {-1}}, {{-1}, {-1}}, {{-1}, {-1}}, {{-1}, {-1}}};
static constinit bool is_caught[count] = {};

i32 signal_number(Signal signal) { return numbers[static_cast<usize>(signal)]; }

// May only do what is possible at any place, so nothing with locks or memory.
void note_signal(i32 number) {
    for (usize i = 0; i < count; i++)
        if (numbers[i] == number)
            write_byte_in_handler(__atomic_load_n(&pipes[i].write_end.number, __ATOMIC_ACQUIRE));
}

// A pipe whose ends do not wait.
static Result<Pipe> make_signal_pipe() {
    auto pipe = make_pipe();
    if (!pipe)
        return pipe.error();
    for (Handle end : {pipe->read_end, pipe->write_end}) {
        if (auto r = set_nonblocking(end, true); !r) {
            (void)close(pipe->read_end);
            (void)close(pipe->write_end);
            return r.error();
        }
    }
    return *pipe;
}

// Returns false if the signal is ignored.
static Result<bool> start_catching(usize i) {
    Locked locked(changes);
    Pipe& pipe = pipes[i];
    if (pipe.read_end.number == -1) {
        auto made = make_signal_pipe();
        if (!made)
            return made.error();
        pipe.read_end = made->read_end;
        __atomic_store_n(&pipe.write_end.number, made->write_end.number, __ATOMIC_RELEASE);
    }
    // What came before the last release is out of date.
    u8 old[64];
    while (read(pipe.read_end, old).value_or(0) > 0) {
    }
    return install_handler(numbers[i]);
}

Result<core::Option<Handle>> catch_signal(Signal signal, core::Location at) {
    const usize i = static_cast<usize>(signal);
    core::check(!__atomic_exchange_n(&is_caught[i], true, __ATOMIC_ACQ_REL),
                "this signal is caught already", at);
    auto result = start_catching(i);
    if (result && *result)
        return pipes[i].read_end;
    __atomic_store_n(&is_caught[i], false, __ATOMIC_RELEASE);
    if (!result)
        return result.error();
    return core::none;
}

void release_signal(Signal signal) {
    const usize i = static_cast<usize>(signal);
    if (!__atomic_load_n(&is_caught[i], __ATOMIC_ACQUIRE))
        return;
    restore_handler(numbers[i]);
    __atomic_store_n(&is_caught[i], false, __ATOMIC_RELEASE);
}

}  // namespace sys
