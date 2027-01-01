// The running program.
export module sys:program;

import core;

export namespace sys {

// Arguments, including the name of the program, which comes first.
core::usize argument_count();
// Panics if the index is out of range.
core::Str argument(core::usize index, core::Location at = core::Location::here());

// Environment variables as "NAME=value". Returns nothing after the last one.
core::Option<core::Str> environment_entry(core::usize index);

// Ends the program after the destructors of global variables.
[[noreturn]] void exit(core::i32 status);
// Ends the program at once, in a way that the system reports as a crash.
[[noreturn]] void abort();

// The panic handler of every program that contains `sys`. Writes the message to standard
// error as "file:line: panic: message" and aborts.
[[noreturn]] void report_panic(const core::Str& message, const core::Location& at);

}  // namespace sys

// Runs before the initialization of every file that imports `sys`.
[[maybe_unused]] static const auto default_panic_handler =
    core::set_panic_handler(sys::report_panic);
