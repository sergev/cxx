module test;

import core;
import io;
import sys;
import text;

using core::Option, core::Location, core::Str, core::usize;

// Tests run in the order of their registration: that of the files, and of the lines in them.
// Plain pointers, because they are used before other global variables are initialized.
static constinit test::Case* first_case = nullptr;
static constinit test::Case* last_case = nullptr;

static usize failures;  // in the current test

test::Case::Case(Str name, void (*body)()) : name_(name), body_(body) {
    if (last_case)
        last_case->next_ = this;
    else
        first_case = this;
    last_case = this;
}

void test::fail(Str message, Location at) {
    failures++;
    io::println("{}:{}: {}", Str::from_c(at.file), at.line, message);
}

static text::String caught_message;
static Location caught_location;

Option<CaughtPanic> run_guarded(void (*function)(void*), void* argument) {
    auto previous = core::set_panic_handler([](const Str& message, const Location& at) {
        caught_message = text::String(message);
        caught_location = at;
        leave();
    });
    bool finished = run_protected([&] { function(argument); });
    core::set_panic_handler(previous);
    if (finished)
        return core::none;
    return CaughtPanic{core::move(caught_message), caught_location};
}

int test::run() {
    Str filter = sys::argument_count() > 1 ? sys::argument(1) : Str();
    usize passed = 0, failed = 0;
    for (Case* c = first_case; c; c = c->next_) {
        if (!text::contains(c->name_, filter))
            continue;
        failures = 0;
        auto call = [](void* body) { reinterpret_cast<void (*)()>(body)(); };
        if (auto panic = run_guarded(call, reinterpret_cast<void*>(c->body_)))
            fail(text::concat("panic: ", panic->message), panic->at);
        if (failures > 0) {
            io::println("FAILED {}", c->name_);
            failed++;
        } else {
            passed++;
        }
    }
    if (passed + failed == 0) {
        if (filter.is_empty())
            io::println("there are no tests");
        else
            io::println("there are no tests with '{}' in their names", filter);
        return filter.is_empty() ? 0 : 1;
    }
    io::println("{} passed, {} failed", passed, failed);
    return failed > 0 ? 1 : 0;
}
