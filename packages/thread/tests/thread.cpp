import alloc;
import collections;
import core;
import env;
import io;
import process;
import sync;
import sys;
import test;
import text;
import thread;
import time;

using namespace core;
using collections::Vec;
using text::String;
using thread::Thread;

static test::Case results{"spawn and join", [] {
    i32 base = 40;
    auto a = thread::spawn([&] { return base + 2; });
    test::equal(a.join(), 42);
    test::check(a.is_finished());
    test::panics([&] { (void)a.join(); }, "the thread was joined before");

    // functions and results that can only be moved
    auto box = alloc::Box<i32>::make(5);
    auto b = thread::spawn([box = core::move(box)] { return alloc::Box<i32>::make(*box + 1); });
    test::equal(*b.join(), 6);
    auto text = thread::spawn([] { return String("text"); });
    test::equal(text.join(), "text");

    auto large = thread::try_spawn([] {
        volatile char stack[10 << 20];
        stack[0] = 1;
        stack[sizeof stack - 1] = 1;
        return stack[0] + stack[sizeof stack - 1];
    }, {.stack_size = 11 << 20});
    test::equal(large->join(), 2);
}};

static test::Case lifetime{"the destructor waits", [] {
    sync::Atomic<i32> count;
    {
        auto slow = thread::spawn([&] {
            time::sleep(time::milliseconds(20));
            count.add(1);
        });
        test::check(!slow.is_finished());
        Thread<void> moved = core::move(slow);
        moved = thread::spawn([&] { count.add(10); });
        test::equal(count.load() % 10, 1);  // the first one was waited for
    }
    test::equal(count.load(), 11);
    Vec<Thread<void>> many;
    for (int i = 0; i < 50; i++)
        many.push(thread::spawn([&] { count.add(1); }));
    for (auto& t : many)
        t.join();
    test::equal(count.load(), 61);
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

// Otherwise a file or a connection would stay open until somebody joins the thread.
static test::Case ownership{"what the function owns ends with the thread", [] {
    sync::Atomic<int> alive{0};
    auto nothing = thread::spawn([owned = Owned(alive)] { test::check(owned.alive_->load() > 0); });
    auto number = thread::spawn([owned = Owned(alive)] { return owned.alive_->load(); });
    while (!nothing.is_finished() || !number.is_finished())
        thread::yield();
    test::equal(alive.load(), 0);
    nothing.join();
    test::check(number.join() > 0);
}};

static thread_local String own("start");

static test::Case storage{"thread_local objects", [] {
    own.append("-main");
    sync::Mutex<collections::Set<u32>> ids;
    thread::parallel(6, [&](usize i) {
        if (i == 5)
            return;  // runs in this thread
        test::equal(own, "start");
        own.push(static_cast<char>('0' + i));
        thread::yield();
        test::equal(own.size(), 6u);
        ids.lock()->insert(thread::id());
    });
    test::equal(own, "start-main");
    test::equal(ids.lock()->size(), 5u);
    test::check(!ids.lock()->contains(thread::id()));
    test::check(thread::processor_count() >= 1);
}};

static test::Case printing{"printing from several threads", [] {
    if (env::variable("PRINT_LINES")) {
        thread::parallel(8, [](usize i) {
            for (int line = 0; line < 500; line++)
                io::println("thread {} line {} {}", i, line, "...............................");
        });
        return;
    }
    process::Command self(env::program_name());
    auto output = *self.argument("printing").variable("PRINT_LINES", "1").capture()->output_text();
    usize lines = 0;
    for (Str line : text::lines(output))
        if (text::starts_with(line, "thread ") && text::ends_with(line, " ...............................") &&
            line.size() <= 53)
            lines++;
    test::equal(lines, 4000u);
}};
