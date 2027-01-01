// Functions that the compiler calls by itself, on every system. See "Functions the compiler
// calls by itself" in docs/toolchain.md.
module sys;

import core;

using core::u64, core::u8;

extern "C" {

// Before and after the first use of a `static` variable inside a function. The first byte
// of the guard is checked by the compiler; the second one marks an initialization that is
// running. There are no threads yet, so nobody has to wait.
int __cxa_guard_acquire(u64* guard) {
    u8* state = reinterpret_cast<u8*>(guard);
    if (state[0])
        return 0;
    if (state[1])
        core::panic("a static variable is used in its own initialization");
    state[1] = 1;
    return 1;
}

void __cxa_guard_release(u64* guard) {
    u8* state = reinterpret_cast<u8*>(guard);
    state[1] = 0;
    __atomic_store_n(&state[0], 1, __ATOMIC_RELEASE);
}

// A call of a pure virtual function, which is possible only in constructors and destructors.
[[noreturn]] void __cxa_pure_virtual() {
    core::panic("a pure virtual function was called");
}

}  // extern "C"
