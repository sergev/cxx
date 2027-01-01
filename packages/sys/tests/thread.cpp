import core;
import sys;
import test;

using namespace core;

static constexpr usize thread_count = 8;

// Runs a function in several threads at once, and waits for all.
template <class F> static void in_threads(F&& function) {
    sys::Thread threads[thread_count];
    for (auto& thread : threads)
        thread = *sys::start_thread([](void* f) { (*static_cast<RemoveReference<F>*>(f))(); },
                                    &function);
    for (auto& thread : threads)
        sys::join_thread(thread);
}

static test::Case locks{"Lock", [] {
    static sys::Lock lock;
    static u64 counter = 0;
    in_threads([] {
        for (int i = 0; i < 20000; i++) {
            sys::Locked locked(lock);
            counter++;
        }
    });
    test::equal(counter, thread_count * 20000);
    test::check(lock.try_lock() && !lock.try_lock());
    lock.unlock();
}};

static test::Case ids{"threads have different numbers", [] {
    static u32 found[thread_count];
    static usize count = 0;
    u32 own = sys::thread_id();
    test::check(own != 0 && own == sys::thread_id());
    in_threads([] { found[__atomic_fetch_add(&count, 1, __ATOMIC_RELAXED)] = sys::thread_id(); });
    for (usize i = 0; i < thread_count; i++) {
        test::not_equal(found[i], own);
        for (usize k = 0; k < i; k++)
            test::not_equal(found[i], found[k]);
    }
    test::check(sys::processor_count() >= 1);
    sys::yield_thread();
}};

namespace {

// Counts the objects that exist.
struct Counted {
    static inline int alive = 0, made = 0;
    int value = 5;
    Counted() {
        __atomic_fetch_add(&alive, 1, __ATOMIC_RELAXED);
        __atomic_fetch_add(&made, 1, __ATOMIC_RELAXED);
    }
    ~Counted() { __atomic_fetch_sub(&alive, 1, __ATOMIC_RELAXED); }
};

}  // namespace

static thread_local int number = 41;
// macOS does not support more than 16 here.
alignas(16) static thread_local char aligned[64];
static thread_local Counted object;

static test::Case storage{"thread_local", [] {
    number = 1;
    static u32 wrong = 0;  // one bit for each check, since threads cannot report failures
    in_threads([] {
        auto expect = [](u32 check, bool condition) {
            if (!condition)
                __atomic_fetch_or(&wrong, u32(1) << check, __ATOMIC_RELAXED);
        };
        expect(0, number == 41);
        expect(1, reinterpret_cast<usize>(aligned) % 16 == 0);
        expect(2, aligned[63] == 0);
        number++;
        aligned[63] = 1;
        // more objects than fit into the first block of destructors
        static thread_local Counted a, b, c, d, e, f, g, h, i, j;
        expect(3, object.value == 5 && j.value == 5);
        expect(4, number == 42);
        object.value = 6;
    });
    test::equal(wrong, 0u);
    test::equal(number, 1);
    test::equal(Counted::made, int(thread_count) * 11);
    test::equal(Counted::alive, 0);
}};

static int slow_value() {
    static int calls = 0;
    sys::sleep(20'000'000);
    return ++calls;
}

static test::Case statics{"static variables in several threads", [] {
    static int sum = 0;
    in_threads([] {
        static int value = slow_value();
        __atomic_fetch_add(&sum, value, __ATOMIC_RELAXED);
    });
    test::equal(sum, int(thread_count));
}};

static test::Case waiting{"wait_on and wake", [] {
    static u32 stage = 0;
    i64 start = sys::steady_clock();
    test::check(!sys::wait_on(stage, 0, 20'000'000));
    test::check(sys::steady_clock() - start >= 19'000'000);
    test::check(sys::wait_on(stage, 1));  // the value is another one already
    test::check(!sys::wait_on(stage, 0, 0));
    auto thread = *sys::start_thread([](void*) {
        while (__atomic_load_n(&stage, __ATOMIC_ACQUIRE) == 0)
            (void)sys::wait_on(stage, 0);
        __atomic_store_n(&stage, 2, __ATOMIC_RELEASE);
        sys::wake_all(stage);
    }, nullptr);
    sys::sleep(5'000'000);
    __atomic_store_n(&stage, 1, __ATOMIC_RELEASE);
    sys::wake_one(stage);
    while (__atomic_load_n(&stage, __ATOMIC_ACQUIRE) != 2)
        (void)sys::wait_on(stage, 1);
    sys::join_thread(thread);
}};

static test::Case stacks{"the stack of a thread", [] {
    // uses most of a large stack
    auto thread = sys::start_thread([](void*) {
        volatile char large[6 << 20];
        for (usize i = 0; i < sizeof large; i += 4096)
            large[i] = 1;
    }, nullptr, 7 << 20);
    sys::join_thread(*thread);
    for (int i = 0; i < 1000; i++)  // the memory comes back
        sys::join_thread(*sys::start_thread([](void*) {}, nullptr, 1));
}};
