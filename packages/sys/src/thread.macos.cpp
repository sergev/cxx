// Threads on macOS.
module sys;

import core;
import :system;

namespace sys {

struct StartArguments {
    void (*function)(void*);
    void* argument;
    u32 copied;
};

static void* thread_main(void* pointer) {
    auto& shared = *static_cast<StartArguments*>(pointer);
    StartArguments arguments = shared;
    __atomic_store_n(&shared.copied, 1, __ATOMIC_RELEASE);
    wake_one(shared.copied);
    // From here on `shared` may be gone.
    arguments.function(arguments.argument);
    return nullptr;
}

Result<Thread> start_thread(void (*function)(void*), void* argument, core::usize stack_size) {
    ThreadAttributes attributes;
    if (int code = pthread_attr_init(&attributes))
        return error_from(code);
    usize page = page_size();
    stack_size = core::max(stack_size + page - 1, 16 * page) / page * page;
    (void)pthread_attr_setstacksize(&attributes, stack_size);
    StartArguments arguments{function, argument, 0};
    Thread thread;
    int code = pthread_create(&thread.state, &attributes, thread_main, &arguments);
    pthread_attr_destroy(&attributes);
    if (code)
        return error_from(code);
    while (__atomic_load_n(&arguments.copied, __ATOMIC_ACQUIRE) == 0)
        (void)wait_on(arguments.copied, 0);
    return thread;
}

void join_thread(Thread thread) {
    if (pthread_join(thread.state, nullptr) != 0)
        core::panic("join_thread: this thread cannot be waited for");
}

core::usize processor_count() {
    constexpr int online = 58;
    return static_cast<usize>(core::max(sysconf(online), 1));
}

void yield_thread() { (void)sched_yield(); }

bool wait_on(const u32& value, u32 expected, i64 timeout) {
    constexpr u32 steady_time = 32;
    constexpr int timed_out = 60;
    void* address = const_cast<u32*>(&value);
    if (timeout < 0) {
        (void)os_sync_wait_on_address(address, expected, sizeof value, 0);
        return true;
    }
    if (timeout == 0)
        return __atomic_load_n(&value, __ATOMIC_ACQUIRE) != expected;
    return os_sync_wait_on_address_with_timeout(address, expected, sizeof value, 0, steady_time,
                                                static_cast<u64>(timeout)) != -1 ||
           *__error() != timed_out;
}

void wake_one(const u32& value) {
    (void)os_sync_wake_by_address_any(const_cast<u32*>(&value), sizeof value, 0);
}

void wake_all(const u32& value) {
    (void)os_sync_wake_by_address_all(const_cast<u32*>(&value), sizeof value, 0);
}

}  // namespace sys
