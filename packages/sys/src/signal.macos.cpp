// Signals on macOS.
module sys;

import core;
import :system;

namespace sys {

static void handle(int number) {
    // The interrupted function may be about to look at the last error.
    int error = *__error();
    note_signal(number);
    *__error() = error;
}

void write_byte_in_handler(int file) {
    const u8 byte = 0;
    (void)::write(file, &byte, 1);  // if the pipe is full, it can be read anyway
}

// Returns false if the signal is ignored.
Result<bool> install_handler(int number) {
    constexpr int restart = 2;  // calls of the system go on
    SignalAction action{handle, 0, restart}, old{};
    if (sigaction(number, nullptr, &old) == -1)
        return error_from(*__error());
    if (reinterpret_cast<usize>(old.handler) == 1)
        return false;
    if (sigaction(number, &action, nullptr) == -1)
        return error_from(*__error());
    return true;
}

void restore_handler(int number) {
    const SignalAction action{};
    (void)sigaction(number, &action, nullptr);
}

}  // namespace sys
