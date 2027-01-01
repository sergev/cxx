// What happens when a program has a bug.
export module core:panic;

import :types;

export namespace core {

class Str;

// A place in the source. As a default argument, `here()` is the place of the call.
struct Location {
    const char* file;
    u32 line;
    const char* function;

    static consteval Location here(const char* file = __builtin_FILE(),
                                   u32 line = __builtin_LINE(),
                                   const char* function = __builtin_FUNCTION()) {
        return {file, line, function};
    }
};

// Stops the program because of a bug in it. The message starts in lower case and has no
// full stop. Without a handler, which the package `sys` installs, nothing is printed.
[[noreturn]] void panic(Str message, Location at = Location::here());

// Panics with a message about the index and the size.
[[noreturn]] void panic_index(usize index, usize size, Location at);

// Panics if the condition is false.
constexpr void check(bool condition, const Str& message, Location at = Location::here());

// Called by `panic`. It must not return.
using PanicHandler = void (*)(const Str& message, const Location& at);

// Returns the previous handler, or null.
PanicHandler set_panic_handler(PanicHandler handler);

}  // namespace core
