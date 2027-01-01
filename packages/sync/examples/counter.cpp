// Several threads count prime numbers together.
import core;
import io;
import sync;
import sys;

struct Work {
    sync::Atomic<core::u32> next{2};
    sync::Mutex<core::u32> found;
};

static bool is_prime(core::u32 n) {
    for (core::u32 d = 2; d * d <= n; d++)
        if (n % d == 0)
            return false;
    return true;
}

static void count(void* argument) {
    Work& work = *static_cast<Work*>(argument);
    core::u32 found = 0;
    for (core::u32 n; (n = work.next.add(1)) < 100000;)
        found += is_prime(n);
    *work.found.lock() += found;
}

// The package `thread` makes this shorter.
int main() {
    Work work;
    sys::Thread threads[4];
    for (auto& thread : threads)
        thread = *sys::start_thread(count, &work);
    for (auto& thread : threads)
        sys::join_thread(thread);
    io::println("There are {} prime numbers below 100000.", *work.found.lock());
}
