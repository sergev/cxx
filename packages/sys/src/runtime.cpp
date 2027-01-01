// Functions that the compiler calls by itself, on every system. See "Functions the compiler
// calls by itself" in docs/toolchain.md.
module sys;

import core;

using core::u32, core::u64, core::u8;

static constexpr u32 waiting = u32(1) << 31;

static void leave_guard(u32* owner) {
    if (__atomic_exchange_n(owner, 0, __ATOMIC_RELEASE) & waiting)
        sys::wake_all(*owner);
}

extern "C" {

// Before and after the first use of a `static` variable inside a function. The first byte
// of the guard is checked by the compiler. The second half is the number of the thread that
// initializes the variable, and its highest bit tells whether others are waiting.
int __cxa_guard_acquire(u64* guard) {
    u8* done = reinterpret_cast<u8*>(guard);
    u32* owner = reinterpret_cast<u32*>(guard) + 1;
    u32 self = sys::thread_id();
    while (!__atomic_load_n(done, __ATOMIC_ACQUIRE)) {
        u32 current = 0;
        if (__atomic_compare_exchange_n(owner, &current, self, false, __ATOMIC_ACQUIRE,
                                        __ATOMIC_ACQUIRE)) {
            // Another thread may have finished since the first check.
            if (!__atomic_load_n(done, __ATOMIC_ACQUIRE))
                return 1;
            leave_guard(owner);
            return 0;
        }
        if ((current & ~waiting) == self)
            core::panic("a static variable is used in its own initialization");
        if ((current & waiting) ||
            __atomic_compare_exchange_n(owner, &current, current | waiting, false, __ATOMIC_ACQUIRE,
                                        __ATOMIC_ACQUIRE))
            (void)sys::wait_on(*owner, current | waiting);
    }
    return 0;
}

void __cxa_guard_release(u64* guard) {
    __atomic_store_n(reinterpret_cast<u8*>(guard), 1, __ATOMIC_RELEASE);
    leave_guard(reinterpret_cast<u32*>(guard) + 1);
}

// A call of a pure virtual function, which is possible only in constructors and destructors.
[[noreturn]] void __cxa_pure_virtual() {
    core::panic("a pure virtual function was called");
}

}  // extern "C"
