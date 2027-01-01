module sys;

import core;

namespace sys {

u32 thread_id() {
    static constinit u32 last_id = 0;
    static constinit thread_local u32 id = 0;
    if (id == 0)
        id = __atomic_add_fetch(&last_id, 1, __ATOMIC_RELAXED);
    return id;
}

void Lock::lock_slowly() {
    // Usually the lock is free again very soon, sooner than the system could stop this thread.
    for (int i = 0; i < 100; i++) {
#if defined(__aarch64__)
        asm volatile("isb");
#elif defined(__x86_64__)
        asm volatile("pause");
#endif
        if (__atomic_load_n(&state_, __ATOMIC_RELAXED) == 0 && try_lock())
            return;
    }
    while (__atomic_exchange_n(&state_, 2, __ATOMIC_ACQUIRE) != 0)
        (void)wait_on(state_, 2);
}

}  // namespace sys
