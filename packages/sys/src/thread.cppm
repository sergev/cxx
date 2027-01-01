// Threads, and waiting for other threads.
export module sys:thread;

import core;
import :error;

export namespace sys {

using core::i64, core::u32;

// A running thread.
struct Thread {
    void* state;
};

// Calls the function in a new thread. The stack size is rounded up to whole pages; memory is
// used only for the part that is needed.
Result<Thread> start_thread(void (*function)(void*), void* argument,
                            core::usize stack_size = 2 * 1024 * 1024);
// Waits until the thread ends, and frees its stack. Must be called exactly once for each thread.
void join_thread(Thread thread);

// The number of the current thread. Different for all threads of this program, and never 0. The
// operating system has other numbers.
u32 thread_id();
// How many threads can run at the same time. At least 1.
core::usize processor_count();
// Lets another thread run, if one is waiting for a processor.
void yield_thread();

// Waits while the value is the expected one, until another thread calls `wake_one` or
// `wake_all` for the same address. May also return without a reason, so check again. Returns
// false if the time in nanoseconds has passed; a negative time means forever.
bool wait_on(const u32& value, u32 expected, i64 timeout = -1);
void wake_one(const u32& value);
void wake_all(const u32& value);

// Lets only one thread at a time continue. Most programs use `sync::Mutex`; this one is for the
// packages below it. Can be a global variable that is ready before the program starts.
class Lock {
public:
    constexpr Lock() = default;
    Lock(const Lock&) = delete;

    // Waits until no other thread has the lock. A thread that has it already waits forever.
    inline void lock() {
        if (!try_lock())
            lock_slowly();
    }
    inline bool try_lock() {
        u32 expected = 0;
        return __atomic_compare_exchange_n(&state_, &expected, 1, false, __ATOMIC_ACQUIRE,
                                           __ATOMIC_RELAXED);
    }
    inline void unlock() {
        if (__atomic_exchange_n(&state_, 0, __ATOMIC_RELEASE) == 2)
            wake_one(state_);
    }

private:
    void lock_slowly();
    u32 state_ = 0;  // 1 if locked, and 2 if another thread may be waiting
};

// Keeps a lock until the end of a block.
class [[nodiscard]] Locked {
public:
    explicit Locked(Lock& lock) : lock_(lock) { lock_.lock(); }
    Locked(const Locked&) = delete;
    ~Locked() { lock_.unlock(); }

private:
    Lock& lock_;
};

}  // namespace sys
