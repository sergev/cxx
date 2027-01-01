// Assertions. Each one reports a failure and returns, so that the test goes on.
export module test:assert;

import core;
import fmt;
import text;
import :run;

// Describes two values, if they can be formatted.
template <class A, class B>
void fail_with_values(core::Str message, const A& a, const B& b, core::Location at) {
    text::String text(message);
    if constexpr (fmt::Formattable<A> && fmt::Formattable<B>)
        fmt::append(text, "\n    left:  {}\n    right: {}", a, b);
    test::fail(text, at);
}

bool check_panic(void (*function)(void*), void* argument, core::Str part, core::Location at);

export namespace test {

// The condition must be true.
inline void check(bool condition, Location at = Location::here()) {
    if (!condition)
        fail("the condition is false", at);
}

// The values must be equal.
template <class A, class B> requires core::Equatable<A, B>
void equal(const A& a, const B& b, Location at = Location::here()) {
    if (!(a == b))
        fail_with_values("the values are not equal", a, b, at);
}

// The values must be different.
template <class A, class B> requires core::Equatable<A, B>
void not_equal(const A& a, const B& b, Location at = Location::here()) {
    if (a == b)
        fail_with_values("the values are equal", a, b, at);
}

// The function must panic, with a message that contains `part`.
template <class F>
void panics(F&& function, Str part = "", Location at = Location::here()) {
    check_panic([](void* f) { (*static_cast<core::RemoveReference<F>*>(f))(); },
                const_cast<void*>(static_cast<const void*>(__builtin_addressof(function))), part,
                at);
}

}  // namespace test
