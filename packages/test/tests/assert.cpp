import core;
import sys;
import test;

// What happens when an assertion fails is tested from outside, in tool/tests/e2e.sh.

static test::Case assertions{"assertions that hold", [] {
    test::check(true);
    test::equal(1, 1L);
    test::equal(core::Str("a"), "a");
    test::not_equal(1, 2);
}};

static void fail_deeply(int depth) {
    if (depth == 0)
        core::panic("at the bottom");
    fail_deeply(depth - 1);
}

static test::Case panics{"panics", [] {
    int reached = 0;
    test::panics([&] {
        reached++;
        fail_deeply(100);
        reached++;
    }, "at the bottom");
    test::equal(reached, 1);
    // one inside another
    test::panics([&] {
        test::panics([] { core::panic("inner"); }, "inner");
        reached = 5;
        core::panic("outer");
    }, "outer");
    test::equal(reached, 5);
}};

static test::Case in_thread{"panics in another thread", [] {
    static int finished = 0;
    sys::Thread thread = *sys::start_thread([](void*) {
        test::panics([] { core::panic("in the thread"); }, "in the thread");
        finished++;
    }, nullptr);
    test::panics([] { core::panic("in the test"); }, "in the test");
    sys::join_thread(thread);
    test::equal(finished, 1);
}};
