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

}  // namespace sys
