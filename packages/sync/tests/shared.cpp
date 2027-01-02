import collections;
import core;
import sync;
import sys;
import test;
import time;

using namespace core;
using sync::Atomic, sync::Channel, sync::SharedMutex;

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

static test::Case guards{"SharedMutex: guards", [] {
    SharedMutex<int> number(1);
    {
        auto a = number.read();
        auto b = *number.try_read();
        test::equal(*a + *b, 2);
        test::check(!number.try_write());
        auto moved = core::move(a);
        test::equal(*moved, 1);
        test::panics([&] { (void)*a; }, "the ReadGuard is empty");
    }
    {
        auto guard = number.write();
        test::check(!number.try_read() && !number.try_write());
        auto moved = core::move(guard);
        *moved = 7;
        test::panics([&] { *guard = 1; }, "the WriteGuard is empty");
    }
    **number.try_write() += 1;
    test::equal(**number.try_read(), 8);
    test::equal(number.unshared(), 8);
}};

static test::Case readers_and_writers{"SharedMutex: many threads", [] {
    // Both numbers are always equal, except while a thread writes.
    struct Pair {
        u64 a = 0, b = 0;
    };
    SharedMutex<Pair> pair;
    Atomic<u64> written;
    for (int writers : {1, 4, 8})
        in_threads([&](int i) {
            for (int k = 0; k < 5000; k++) {
                if (i < writers && k % (i + 1) == 0) {
                    auto guard = pair.write();
                    guard->a++;
                    guard->b++;
                    written.add(1);
                } else if (k % 16 == 0) {
                    if (auto guard = pair.try_read())
                        test::equal((*guard)->a, (*guard)->b);
                    if (auto guard = pair.try_write()) {
                        (*guard)->a++;
                        (*guard)->b++;
                        written.add(1);
                    }
                } else {
                    auto guard = pair.read();
                    test::equal(guard->a, guard->b);
                }
            }
        });
    test::equal(pair.unshared().a, written.load());
    test::equal(pair.unshared().b, written.load());
}};

static test::Case at_once{"SharedMutex: several read at the same time", [] {
    SharedMutex<int> value(3);
    Atomic<u32> inside;
    in_threads([&](int) {
        auto guard = value.read();
        inside.add(1);
        inside.wake_all();
        for (u32 now; (now = inside.load()) < 8;)  // ends only if all are here together
            inside.wait(now);
    });
    test::equal(inside.load(), 8u);
}};

// Neither readers that never pause nor writers that never pause keep the others out.
static test::Case fairness{"SharedMutex: nobody waits forever", [] {
    for (bool is_writer_alone : {true, false}) {
        SharedMutex<int> value;
        Atomic<bool> is_over;
        in_threads([&](int i) {
            if (i == 0) {
                for (int k = 0; k < 100; k++) {
                    if (is_writer_alone)
                        ++*value.write();
                    else
                        (void)*value.read();
                }
                is_over.store(true);
            }
            while (!is_over.load()) {
                if (is_writer_alone)
                    (void)*value.read();
                else
                    ++*value.write();
            }
        });
    }
}};

namespace {

struct MoveOnly {
    int value;
    explicit MoveOnly(int v) : value(v) {}
    MoveOnly(MoveOnly&& other) : value(exchange(other.value, 0)) {}
    MoveOnly& operator=(MoveOnly&& other) {
        value = exchange(other.value, 0);
        return *this;
    }
};

}  // namespace

static test::Case channel{"Channel: one thread", [] {
    Channel<MoveOnly> channel(2);
    test::check(!channel.try_receive());
    test::check(channel.send(MoveOnly(1)) && channel.try_send(MoveOnly(2)));
    MoveOnly third(3);
    test::check(!channel.try_send(core::move(third)));
    test::equal(third.value, 3);  // not lost
    test::equal(channel.size(), 2u);
    test::equal(channel.receive()->value, 1);
    test::check(channel.try_send(core::move(third)));
    test::equal(third.value, 0);

    test::check(!channel.is_closed());
    channel.close();
    channel.close();
    test::check(channel.is_closed() && !channel.is_finished());
    test::check(!channel.send(MoveOnly(4)) && !channel.try_send(MoveOnly(4)));
    test::equal(channel.receive()->value, 2);
    test::equal(channel.try_receive()->value, 3);
    test::check(channel.is_finished());
    test::check(!channel.receive() && !channel.try_receive());
    test::check(!channel.receive_for(time::hours(1)));

    Channel<int> numbers;
    auto start = time::Instant::now();
    test::check(!numbers.receive_for(time::milliseconds(20)));
    test::check(start.elapsed() >= time::milliseconds(20));
    test::check(!numbers.is_finished());
    const int five = 5;
    test::check(numbers.try_send(five));
    test::equal(*numbers.receive_for(time::milliseconds(20)), 5);
    test::panics([] { Channel<int> none(0); }, "a Channel needs room for at least one value");
}};

static test::Case many_to_many{"Channel: many threads", [] {
    for (usize capacity : {usize(1), usize(3), max_of<usize>}) {
        Channel<u32> channel(capacity);
        Atomic<u32> senders{4}, sum, count;
        in_threads([&](int i) {
            if (i < 4) {
                for (u32 k = 1; k <= 2000; k++)
                    test::check(channel.send(k * 4 + u32(i)));
                if (senders.subtract(1) == 1)
                    channel.close();
                return;
            }
            u32 last[4] = {};
            while (auto value = i % 2 ? channel.receive() : channel.receive_for(time::hours(1))) {
                // in the order in which each thread has sent them
                test::check(*value / 4 > last[*value % 4]);
                last[*value % 4] = *value / 4;
                sum.add(*value / 4);
                count.add(1);
            }
        });
        test::equal(count.load(), 8000u);
        test::equal(sum.load(), 4u * 2001000u);
        test::check(channel.is_finished());
    }
}};

static test::Case closing{"Channel: close ends all waiting", [] {
    Channel<int> full(1), empty;
    full.send(1);
    Atomic<u32> ended;
    in_threads([&](int i) {
        if (i == 0) {
            time::sleep(time::milliseconds(20));
            full.close();
            empty.close();
        } else if (i % 2) {
            test::check(!full.send(2));
        } else {
            test::check(!empty.receive());
        }
        ended.add(1);
    });
    test::equal(ended.load(), 8u);
    test::equal(full.size(), 1u);
}};

// Whoever receives the last value may destroy the Channel at once.
static test::Case short_life{"Channel: destroyed after the last value", [] {
    for (int i = 0; i < 500; i++) {
        struct Once {
            Channel<int> channel;
        };
        alignas(Once) unsigned char place[sizeof(Once)];
        auto* once = ::new (static_cast<void*>(place)) Once();
        auto send = [](void* o) { static_cast<Once*>(o)->channel.send(5); };
        auto thread = *sys::start_thread(send, once);
        test::equal(*once->channel.receive(), 5);
        once->~Once();
        sys::join_thread(thread);
    }
}};
