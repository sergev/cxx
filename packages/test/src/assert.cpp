module test;

import core;
import text;

using core::Location, core::Str;

bool check_panic(void (*function)(void*), void* argument, Str part, Location at) {
    auto panic = run_guarded(function, argument);
    if (!panic) {
        test::fail("there was no panic", at);
        return false;
    }
    if (!text::contains(panic->message, part)) {
        test::fail(text::concat("the panic has another message: ", panic->message), at);
        return false;
    }
    return true;
}
