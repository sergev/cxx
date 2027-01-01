// Calculating with integers.
export module math:integer;

import core;
import :bits;

export namespace math {

using core::Integer, core::Location, core::SignedInteger, core::usize;

// The exact result, or nothing if it does not fit into T.
template <Integer T> constexpr Option<T> checked_add(T a, core::Identity<T> b) {
    T result;
    return __builtin_add_overflow(a, b, &result) ? Option<T>() : Option<T>(result);
}
template <Integer T> constexpr Option<T> checked_subtract(T a, core::Identity<T> b) {
    T result;
    return __builtin_sub_overflow(a, b, &result) ? Option<T>() : Option<T>(result);
}
template <Integer T> constexpr Option<T> checked_multiply(T a, core::Identity<T> b) {
    T result;
    return __builtin_mul_overflow(a, b, &result) ? Option<T>() : Option<T>(result);
}

// The exact result or, if it does not fit, the nearest value of T.
template <Integer T> constexpr T saturating_add(T a, core::Identity<T> b) {
    return checked_add(a, b).value_or(b < 0 ? core::min_of<T> : core::max_of<T>);
}
template <Integer T> constexpr T saturating_subtract(T a, core::Identity<T> b) {
    return checked_subtract(a, b).value_or(b < 0 ? core::max_of<T> : core::min_of<T>);
}
template <Integer T> constexpr T saturating_multiply(T a, core::Identity<T> b) {
    return checked_multiply(a, b).value_or((a < 0) != (b < 0) ? core::min_of<T>
                                                              : core::max_of<T>);
}

// The distance from 0. Always fits, because the result is unsigned.
template <Integer T> constexpr auto magnitude(T value) {
    using U = core::MakeUnsigned<T>;
    return static_cast<U>(value < 0 ? U(0) - static_cast<U>(value) : static_cast<U>(value));
}
// -1, 0 or 1.
template <SignedInteger T> constexpr T sign(T value) {
    return static_cast<T>((value > 0) - (value < 0));
}

// Division rounded down, and what is left. Unlike `/` and `%`, the rest has the sign of the
// divisor: modulo(-1, 7) is 6. Panics if the divisor is 0.
template <Integer T>
constexpr T floor_divide(T a, core::Identity<T> b, Location at = Location::here()) {
    core::check(b != 0, "division by zero", at);
    T quotient = static_cast<T>(a / b);
    return static_cast<T>(quotient - (a % b != 0 && (a < 0) != (b < 0)));
}
template <Integer T>
constexpr T modulo(T a, core::Identity<T> b, Location at = Location::here()) {
    core::check(b != 0, "division by zero", at);
    if constexpr (SignedInteger<T>)
        if (b == -1)
            return 0;
    T rest = static_cast<T>(a % b);
    return static_cast<T>(rest != 0 && (rest < 0) != (b < 0) ? rest + b : rest);
}

// The greatest common divisor. 0 if both numbers are 0.
template <core::UnsignedInteger T> constexpr T gcd(T a, core::Identity<T> b) {
    while (b != 0)
        a = core::exchange(b, static_cast<T>(a % b));
    return a;
}
// The least common multiple, if it fits into T.
template <core::UnsignedInteger T> constexpr Option<T> lcm(T a, core::Identity<T> b) {
    return a == 0 || b == 0 ? Option<T>(T(0)) : checked_multiply(static_cast<T>(a / gcd(a, b)), b);
}

// base * base * ..., if it fits into T. 1 if the exponent is 0.
template <Integer T> constexpr Option<T> checked_power(T base, u32 exponent) {
    Option<T> result = T(1), factor = base;
    for (; exponent != 0; exponent >>= 1) {
        if (!factor)
            return core::none;
        if (exponent & 1) {
            result = checked_multiply(*result, *factor);
            if (!result)
                return core::none;
        }
        factor = checked_multiply(*factor, *factor);
    }
    return result;
}

// The square root, rounded down.
template <core::UnsignedInteger T> constexpr T integer_sqrt(T value) {
    T result = 0;
    for (u32 bit = (bit_width(value) + 1) / 2; bit-- > 0;) {
        T next = static_cast<T>(result | T(1) << bit);
        if (next <= value / next)
            result = next;
    }
    return result;
}

}  // namespace math
