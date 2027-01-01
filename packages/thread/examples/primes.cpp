// Counts prime numbers with all processors.
import core;
import io;
import sync;
import thread;
import time;

static bool is_prime(core::u32 n) {
    for (core::u32 d = 2; d * d <= n; d++)
        if (n % d == 0)
            return false;
    return n >= 2;
}

int main() {
    constexpr core::u32 end = 1'000'000, block = 1000;
    auto start = time::Instant::now();
    sync::Atomic<core::u32> next, found;
    thread::parallel(thread::processor_count(), [&](core::usize) {
        // Each thread takes the next block of numbers when it is ready for more.
        for (core::u32 first; (first = next.add(block)) < end;)
            for (core::u32 n = first; n < first + block; n++)
                if (is_prime(n))
                    found.add(1);
    });
    io::println("{} prime numbers below {}, in {}", found.load(), end, start.elapsed());
}
