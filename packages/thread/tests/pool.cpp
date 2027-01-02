import alloc;
import collections;
import core;
import sync;
import test;
import text;
import thread;
import time;

using namespace core;
using collections::Vec;
using text::String;
using thread::Pool, thread::Task;

static test::Case results{"Pool: results", [] {
    Pool pool(3);
    test::equal(pool.size(), 3u);
    i32 base = 40;
    auto a = pool.spawn([&] { return base + 2; });
    test::equal(a.join(), 42);
    test::check(a.is_finished());
    test::panics([&] { (void)a.join(); }, "the task was joined before");

    // functions and results that can only be moved
    auto box = alloc::Box<i32>::make(5);
    auto b = pool.spawn([box = core::move(box)] { return alloc::Box<i32>::make(*box + 1); });
    test::equal(*b.join(), 6);

    Vec<Task<String>> many;
    for (i32 i = 0; i < 1000; i++)
        many.push(pool.spawn([i] { return text::repeat("x", usize(i % 7)); }));
    for (usize i = 0; i < 1000; i++)
        test::equal(many[i].join().size(), i % 7);

    test::check(Pool().size() == thread::processor_count());
    test::panics([] { Pool none(0); }, "a Pool needs at least one thread");
}};

static test::Case lifetime{"Pool: waiting", [] {
    sync::Atomic<u32> count;
    {
        Pool pool(4);
        for (int i = 0; i < 200; i++)
            pool.add([&] { count.add(1); });
        pool.wait();
        test::equal(count.load(), 200u);
        pool.wait();
        // A function can add others, and both `wait` and the destructor wait for them too.
        for (int i = 0; i < 10; i++)
            pool.add([&] {
                for (int k = 0; k < 10; k++)
                    pool.add([&] {
                        thread::yield();
                        count.add(1);
                    });
            });
    }
    test::equal(count.load(), 300u);
    {
        Pool unused(2);
    }

    // The destructor of a Task waits, and so does assigning to it.
    Pool pool(2);
    {
        auto slow = pool.spawn([&] {
            time::sleep(time::milliseconds(10));
            count.add(1);
        });
        slow = pool.spawn([&] { count.add(1); });
        test::check(count.load() >= 301);
    }
    test::equal(count.load(), 302u);
}};

static test::Case outliving{"Pool: a Task may live longer", [] {
    Vec<Task<int>> tasks;
    {
        Pool pool(2);
        for (int i = 0; i < 20; i++)
            tasks.push(pool.spawn([i] { return i; }));
    }
    for (int i = 0; i < 20; i++) {
        test::check(tasks[usize(i)].is_finished());
        test::equal(tasks[usize(i)].join(), i);
    }
}};

static u64 fibonacci(Pool& pool, u64 n) {
    if (n < 2)
        return n;
    auto other = pool.spawn([&pool, n] { return fibonacci(pool, n - 1); });
    u64 result = fibonacci(pool, n - 2);
    return result + other.join();
}

// With threads that only wait, this would stop as soon as all of them do.
static test::Case nested{"Pool: functions that wait for others", [] {
    for (usize threads : {1, 2, 8}) {
        Pool pool(threads);
        test::equal(pool.spawn([&] { return fibonacci(pool, 15); }).join(), 610u);
        sync::Atomic<u32> count;
        pool.parallel(10, [&](usize) { pool.parallel(10, [&](usize) { count.add(1); }); });
        test::equal(count.load(), 100u);
    }
}};

static test::Case limited{"Pool: the number of threads", [] {
    Pool pool(3);
    sync::Mutex<collections::Set<u32>> ids;
    sync::Atomic<u32> running, most;
    auto work = [&] {
        u32 now = running.add(1) + 1;
        most.update([&](u32 old) { return max(old, now); });
        ids.lock()->insert(thread::id());
        time::sleep(time::milliseconds(1));
        running.subtract(1);
    };
    for (int i = 0; i < 60; i++)
        pool.add(work);
    pool.wait();
    test::equal(most.load(), 3u);
    test::equal(ids.lock()->size(), 3u);

    // A thread that is free is used again.
    Pool quiet(8);
    ids.lock()->clear();
    for (int i = 0; i < 20; i++) {
        quiet.add(work);
        quiet.wait();
        time::sleep(time::milliseconds(1));
    }
    test::check(ids.lock()->size() < 8);
}};

static test::Case parallel{"Pool: parallel", [] {
    Pool pool(4);
    for (usize count : {0, 1, 3, 4, 5, 1000}) {
        Vec<u32> calls;
        calls.resize(count, 0);
        pool.parallel(count, [&](usize i) { calls[i]++; });  // each element in only one thread
        for (u32 n : calls)
            test::equal(n, 1u);
    }
}};

namespace {

// Says when it is destroyed.
struct Owned {
    explicit Owned(sync::Atomic<int>& alive) : alive_(&alive) { alive.add(1); }
    Owned(Owned&& other) : alive_(exchange(other.alive_, nullptr)) {}
    ~Owned() {
        if (alive_)
            alive_->subtract(1);
    }
    sync::Atomic<int>* alive_;
};

}  // namespace

static test::Case ownership{"Pool: what a function owns ends with it", [] {
    sync::Atomic<int> alive{0};
    Pool pool(2);
    auto task = pool.spawn([owned = Owned(alive)] { return Owned(*owned.alive_); });
    while (!task.is_finished())
        thread::yield();
    test::equal(alive.load(), 1);  // the result
    { auto result = task.join(); }
    test::equal(alive.load(), 0);
    pool.add([owned = Owned(alive)] { (void)owned; });
    pool.wait();
    test::equal(alive.load(), 0);
    { auto ignored = pool.spawn([&] { return Owned(alive); }); }
    pool.wait();
    while (alive.load() != 0)  // the thread may be the last owner
        thread::yield();
}};

static test::Case own_wait{"Pool: waiting for itself", [] {
    Pool pool(1);
    pool.spawn([&] {
        test::panics([&] { pool.wait(); }, "a function of a Pool cannot wait for the whole Pool");
    }).join();
}};
