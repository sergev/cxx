import alloc;
import core;
import sync;
import sys;
import test;
import time;

using namespace core;
using sync::Arc, sync::Atomic, sync::Condition, sync::Mutex;

// Runs a function in several threads at once, with the number of the thread, and waits for all.
template <class F> static void in_threads(F&& function) {
    struct Call {
        core::RemoveReference<F>* function;
        int number;
    } calls[8];
    sys::Thread threads[8];
    for (int i = 0; i < 8; i++) {
        calls[i] = {&function, i};
        threads[i] = *sys::start_thread([](void* c) {
            (*static_cast<Call*>(c)->function)(static_cast<Call*>(c)->number);
        }, &calls[i]);
    }
    for (auto& thread : threads)
        sys::join_thread(thread);
}

static test::Case atomics{"Atomic", [] {
    Atomic<i32> number(5);
    test::equal(number.add(3), 5);
    test::equal(number.subtract(1), 8);
    test::equal(number.bit_or(8), 7);
    test::equal(number.bit_and(12), 15);
    test::equal(number.bit_xor(1), 12);
    test::equal(number.exchange(20), 13);
    i32 expected = 1;
    test::check(!number.compare_exchange(expected, 2) && expected == 20);
    test::check(number.compare_exchange(expected, 2, sync::Order::acquire_release));
    test::equal(number.update([](i32 n) { return n * 10; }), 2);
    test::equal(number.load(), 20);
    enum class Color : u8 { red, green };
    Atomic<Color> color(Color::red);
    color.store(Color::green);
    test::check(color.load() == Color::green);

    Atomic<u64> sum;
    in_threads([&](int i) {
        for (int k = 0; k < 10000; k++) {
            sum.add(1, sync::Order::relaxed);
            sum.update([&](u64 n) { return n + u64(i); });
        }
    });
    test::equal(sum.load(), 80000u + 280000u);
}};

static test::Case atomic_wait{"Atomic: waiting", [] {
    Atomic<u32> turn;
    u32 order[8] = {};
    in_threads([&](int i) {
        for (u32 now; (now = turn.load()) != u32(i);)
            turn.wait(now);
        order[i] = turn.add(1);
        turn.wake_all();
    });
    for (u32 i = 0; i < 8; i++)
        test::equal(order[i], i);
    test::check(!turn.wait_for(8, time::milliseconds(10)) && turn.wait_for(7, time::seconds(10)));
}};

static test::Case mutexes{"Mutex", [] {
    Mutex<u64> number(1);
    in_threads([&](int) {
        for (int i = 0; i < 10000; i++)
            ++*number.lock();
    });
    test::equal(number.unshared(), 80001u);
    {
        auto guard = number.lock();
        test::check(!number.try_lock());
        auto moved = core::move(guard);
        *moved = 7;
        test::panics([&] { *guard = 1; }, "the Guard is empty");
    }
    test::equal(**number.try_lock(), 7u);
}};

static test::Case conditions{"Condition", [] {
    // A queue for at most 3 numbers, with 4 threads on each side
    struct Queue {
        u32 numbers[3];
        u32 size = 0;
    };
    Mutex<Queue> queue;
    Condition not_empty, not_full;
    Atomic<u32> sum;
    in_threads([&](int i) {
        for (u32 k = 1; k <= 1000; k++) {
            auto q = queue.lock();
            if (i % 2 == 0) {
                not_full.wait(q, [](const Queue& q) { return q.size < 3; });
                q->numbers[q->size++] = k;
                not_empty.wake_one();
            } else {
                not_empty.wait(q, [](const Queue& q) { return q.size > 0; });
                sum.add(q->numbers[--q->size]);
                not_full.wake_one();
            }
        }
    });
    test::equal(sum.load(), 4u * 500500u);
    auto q = queue.lock();
    auto start = time::Instant::now();
    test::check(!not_empty.wait_for(q, time::milliseconds(20), [](const Queue& q) { return q.size > 0; }));
    test::check(start.elapsed() >= time::milliseconds(20));
    test::check(not_empty.wait_for(q, time::seconds(0), [](const Queue& q) { return q.size == 0; }));
}};

namespace {

struct Counted {
    static inline Atomic<i32> alive;
    int value;
    explicit Counted(int v) : value(v) { alive.add(1); }
    ~Counted() { alive.subtract(1); }
};

}  // namespace

static test::Case shared{"Arc", [] {
    sync::Weak<Counted> weak;
    {
        auto first = Arc<Counted>::make(5);
        weak = first.weak();
        in_threads([&](int) {
            for (int i = 0; i < 3000; i++) {
                Arc<Counted> copy = first;
                auto other = weak;
                test::equal((*other.upgrade())->value, 5);
            }
        });
        test::equal(first.owner_count(), 1u);
        Arc<Counted> moved = core::move(first);
        test::check(first.is_empty() && !is_same(first, moved));
        test::panics([&] { (void)*first; }, "the Arc is empty");
    }
    test::check(!weak.upgrade());
    test::equal(Counted::alive.load(), 0);

    // the last owner may be any thread
    for (int round = 0; round < 50; round++) {
        Arc<Counted> owners[8] = {
            Arc<Counted>::make(1), Arc<Counted>::make(1), Arc<Counted>::make(1), Arc<Counted>::make(1),
            Arc<Counted>::make(1), Arc<Counted>::make(1), Arc<Counted>::make(1), Arc<Counted>::make(1)};
        for (int i = 1; i < 8; i++)
            owners[i] = owners[0];
        in_threads([&](int i) { Arc<Counted> last = core::move(owners[i]); });
        test::equal(Counted::alive.load(), 0);
    }
}};
