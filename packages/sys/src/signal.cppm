// Signals: what the system or a person wants this program to do.
export module sys:signal;

import core;
import :error;
import :file;

export namespace sys {

enum class Signal : u8 {
    interrupt,  // Ctrl-C
    terminate,  // another program asks this one to end, or the computer is shut down
    hang_up,    // the window of the terminal was closed
    resize,     // the window of the terminal has another size now
};

// From now on, the signal does not end the program. Instead, the file that this returns can be read
// whenever the signal came: see `poll`. Read all bytes, which mean nothing, before waiting again.
// Reading never waits. The file is the same for each call, and must not be closed.
//
// Returns nothing if whoever started this program wants the signal to be ignored, as `nohup` does.
// Then it stays ignored. Panics if the signal is caught already.
Result<core::Option<Handle>> catch_signal(Signal signal,
                                          core::Location at = core::Location::here());
// The signal does again what it did at the start.
void release_signal(Signal signal);

// The number that the system uses, which is also in an ExitStatus.
core::i32 signal_number(Signal signal);

}  // namespace sys
