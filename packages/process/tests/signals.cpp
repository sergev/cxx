import core;
import env;
import fmt;
import io;
import process;
import sync;
import sys;
import test;
import text;
import thread;
import time;

using core::Str;
using process::Command, process::Signal, process::Signals;

// Sends a signal to this program.
static void send(Str name) {
    auto status = Command("sh")
                      .argument("-c")
                      .argument(fmt::format("kill -{} {}", name, sys::process_id()))
                      .run();
    test::check(status->is_success());
}

// Whether this program was started like this. A shell does so with Ctrl-C for programs in the
// background, and `nohup` with `hang_up`.
static bool is_ignored(Signal signal) {
    auto file = *sys::catch_signal(signal);
    sys::release_signal(signal);
    return !file;
}

// Sends a signal, and returns what has arrived. Never waits forever.
static core::Option<Signal> send_and_wait(Str name, Signals& signals) {
    send(name);
    return signals.wait_for(time::seconds(10));
}

static test::Case waiting{"Signals: waiting", [] {
    const bool has_interrupt = !is_ignored(Signal::interrupt);
    const bool has_hang_up = !is_ignored(Signal::hang_up);
    auto signals = *Signals::create({Signal::interrupt, Signal::terminate, Signal::hang_up});
    auto size = *Signals::create({Signal::resize});
    test::check(!signals.try_wait() && !size.try_wait());
    test::check(send_and_wait("TERM", signals) == Signal::terminate);
    if (has_hang_up)
        test::check(send_and_wait("HUP", signals) == Signal::hang_up);
    if (has_interrupt)
        test::check(send_and_wait("INT", signals) == Signal::interrupt);
    test::check(send_and_wait("WINCH", size) == Signal::resize);
    send("TERM");
    test::check(send_and_wait("TERM", signals) == Signal::terminate);
    test::check(!signals.try_wait());  // both count once

    auto start = time::Instant::now();
    test::check(!signals.wait_for(time::milliseconds(20)));
    test::check(start.elapsed() >= time::milliseconds(20));
    test::equal(process::shell_code(Signal::interrupt), 130);

    auto moved = core::move(signals);
    test::check(send_and_wait("TERM", moved) == Signal::terminate);
    test::panics([&] { (void)signals.try_wait(); }, "the Signals were moved");
    test::panics([] { (void)Signals::create({Signal::terminate}); },
                 "this signal is caught already");
    moved = core::move(size);  // and the other signals are free again
    auto again = *Signals::create({Signal::terminate});
    test::check(send_and_wait("WINCH", moved) == Signal::resize);
}};

static test::Case shut_down{"Signals: shut_down", [] {
    auto signals = *Signals::create({Signal::terminate});
    sync::Atomic<bool> has_ended;
    auto waiting = thread::spawn([&] {
        bool is_nothing = !signals.wait();
        has_ended.store(true);
        return is_nothing;
    });
    time::sleep(time::milliseconds(10));
    test::check(!has_ended.load());
    signals.shut_down();
    test::check(waiting.join());
    test::check(!signals.wait());
}};

// This test starts its own program again, which then sends a signal to itself.
static test::Case defaults{"Signals: what others want", [] {
    if (auto role = env::variable("SIGNALS_ROLE")) {
        const bool is_released = *role == "released";
        {
            auto signals = *Signals::create({Signal::hang_up, Signal::terminate});
            if (!is_released) {
                send("HUP");
                test::check(!signals.wait_for(time::milliseconds(50)));
            }
        }
        send(is_released ? Str("TERM") : Str("HUP"));
        time::sleep(time::seconds(is_released ? 10 : 0));
        io::println("still here");
        return;
    }
    auto run = [](Str role, Str before) {
        return *Command("sh")
                    .arguments({"-c", fmt::format("{} exec \"$0\" 'what others'", before),
                                env::program_name()})
                    .variable("SIGNALS_ROLE", role)
                    .capture();
    };
    auto ignored = run("ignored", "trap '' HUP;");
    test::check(ignored.status.is_success());
    test::check(text::contains(*ignored.output_text(), "still here"));
    // After the destructor, it ends the program again.
    test::equal(run("released", "").status.signal(), 15);
}};
