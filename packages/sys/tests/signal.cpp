import core;
import sys;
import test;

using namespace core;
using sys::Signal;

static bool is_ready(sys::Handle file, i64 timeout) {
    sys::PollItem items[] = {{file, true, false}};
    return *sys::poll(items, timeout);
}

static test::Case signals{"signals", [] {
    auto file = **sys::catch_signal(Signal::terminate);
    test::check(!is_ready(file, 0));
    test::panics([] { (void)sys::catch_signal(Signal::terminate); },
                 "this signal is caught already");
    u8 bytes[10];
    for (int i = 0; i < 2; i++) {
        *sys::stop({sys::process_id()}, sys::StopRequest::ask);
        test::check(is_ready(file, 10'000'000'000));
        test::equal(*sys::read(file, bytes), 1u);
        test::check(sys::read(file, bytes).error() == sys::ErrorKind::would_block);
    }

    // What nobody has read is forgotten.
    *sys::stop({sys::process_id()}, sys::StopRequest::ask);
    test::check(is_ready(file, 10'000'000'000));
    sys::release_signal(Signal::terminate);
    sys::release_signal(Signal::terminate);
    test::check(**sys::catch_signal(Signal::terminate) == file);
    test::check(!is_ready(file, 0));
    sys::release_signal(Signal::terminate);
    test::equal(sys::signal_number(Signal::interrupt), 2);
}};

// Another thread sends signals all the time. Waiting must neither fail nor take longer.
static test::Case interruptions{"signals do not disturb", [] {
    auto file = **sys::catch_signal(Signal::terminate);
    static u32 is_over;
    __atomic_store_n(&is_over, 0, __ATOMIC_SEQ_CST);
    auto sender = *sys::start_thread([](void*) {
        while (!__atomic_load_n(&is_over, __ATOMIC_SEQ_CST)) {
            (void)sys::stop({sys::process_id()}, sys::StopRequest::ask);
            sys::sleep(2'000'000);
        }
    }, nullptr);
    auto pipe = *sys::make_pipe();
    i64 start = sys::steady_clock();
    test::check(!is_ready(pipe.read_end, 100'000'000));
    sys::sleep(100'000'000);
    u32 value = 0;
    while (sys::steady_clock() - start < 300'000'000)
        (void)sys::wait_on(value, 0, 10'000'000);
    i64 passed = sys::steady_clock() - start;
    test::check(passed >= 300'000'000 && passed < 2'000'000'000);
    __atomic_store_n(&is_over, 1, __ATOMIC_SEQ_CST);
    sys::join_thread(sender);
    sys::release_signal(Signal::terminate);
    (void)file;
    (void)sys::close(pipe.read_end);
    (void)sys::close(pipe.write_end);
}};

static test::Case terminal{"terminal_size", [] {
    auto pipe = *sys::make_pipe();
    test::check(!sys::terminal_size(pipe.read_end));
    test::check(!sys::terminal_size({-1}));
    (void)sys::close(pipe.read_end);
    (void)sys::close(pipe.write_end);
}};
