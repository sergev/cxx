// Exact operations on floating-point numbers: rounding, remainders and their parts.
export module math:real;

import core;
import :constants;

// The bits of a number: the sign, the exponent and the digits.
template <core::Float T> struct Layout {
    using Bits = core::u64;
    static constexpr int digits = 52, bias = 1023, max_exponent = 0x7ff;
};
template <> struct Layout<core::f32> {
    using Bits = core::u32;
    static constexpr int digits = 23, bias = 127, max_exponent = 0xff;
};

export namespace math {

using core::i32, core::i64, core::u64;

template <Float T> constexpr auto to_bits(T value) {
    return __builtin_bit_cast(typename Layout<T>::Bits, value);
}
constexpr f64 from_bits(u64 bits) { return __builtin_bit_cast(f64, bits); }
constexpr f32 from_bits(core::u32 bits) { return __builtin_bit_cast(f32, bits); }

template <Float T> constexpr bool is_nan(T value) { return value != value; }
template <Float T> constexpr bool is_infinite(T value) {
    return value == infinity<T> || value == -infinity<T>;
}
template <Float T> constexpr bool is_finite(T value) { return value - value == 0; }
// Whether the sign is minus, which even 0 and NaN can have.
template <Float T> constexpr bool has_minus(T value) { return to_bits(value) >> (sizeof(T) * 8 - 1); }

template <Float T> constexpr T abs(T value) {
    return from_bits(static_cast<typename Layout<T>::Bits>(to_bits(value) << 1 >> 1));
}
// `value` with the sign of `sign`.
template <Float T> constexpr T copy_sign(T value, core::Identity<T> sign) {
    return has_minus(value) == has_minus(sign) ? value : -value;
}

// Rounds to an integer: towards zero, down and up.
template <Float T> constexpr T trunc(T value) {
    // Larger numbers are integers already.
    constexpr T limit = static_cast<T>(i64(1) << Layout<T>::digits);
    if (!(abs(value) < limit))
        return value;
    return copy_sign(static_cast<T>(static_cast<i64>(value)), value);
}
template <Float T> constexpr T floor(T value) {
    T result = trunc(value);
    return result > value ? result - 1 : result;
}
template <Float T> constexpr T ceil(T value) {
    T result = trunc(value);
    return result < value ? copy_sign(result + 1, value) : result;
}
// To the nearest integer. In the middle between two, `round` takes the one further from zero and
// `round_even` the even one.
template <Float T> constexpr T round(T value) {
    T result = trunc(value);
    return abs(value - result) >= T(0.5) ? result + copy_sign(T(1), value) : result;
}
template <Float T> constexpr T round_even(T value) {
    T result = trunc(value), rest = abs(value - result);
    bool up = rest > T(0.5) || (rest == T(0.5) && trunc(result / 2) != result / 2);
    return up ? result + copy_sign(T(1), value) : result;
}

template <Float T> struct Parts {
    T fraction;    // from 0.5 up to 1, with the sign of the number
    i32 exponent;  // number = fraction * 2^exponent
};
// 0, infinity and NaN have the exponent 0.
template <Float T> constexpr Parts<T> split(T value) {
    using L = Layout<T>;
    if (value == 0 || !is_finite(value))
        return {value, 0};
    i32 exponent = 0;
    if (abs(value) < smallest_normal<T>) {
        value *= static_cast<T>(i64(1) << (L::digits + 1));
        exponent = -(L::digits + 1);
    }
    auto bits = to_bits(value);
    constexpr auto mask = static_cast<typename L::Bits>(L::max_exponent) << L::digits;
    exponent += static_cast<i32>((bits & mask) >> L::digits) - (L::bias - 1);
    return {from_bits(static_cast<typename L::Bits>(
                (bits & ~mask) | static_cast<typename L::Bits>(L::bias - 1) << L::digits)),
            exponent};
}
// value * 2^exponent, rounded only once.
template <Float T> constexpr T scale(T value, i32 exponent) {
    using L = Layout<T>;
    auto power = [](i32 n) {
        return from_bits(static_cast<typename L::Bits>(
            static_cast<typename L::Bits>(n + L::bias) << L::digits));
    };
    constexpr i32 most = L::bias, least = 1 - L::bias + L::digits + 1;
    for (int i = 0; i < 2 && exponent > most; i++, exponent -= most)
        value *= power(most);
    // Keep the number large until the last step, which is the only one that rounds.
    for (int i = 0; i < 2 && exponent < 1 - L::bias; i++, exponent -= least)
        value *= power(least);
    return value * power(core::min(core::max(exponent, 1 - L::bias), most));
}

// The neighbor that is a little larger or smaller.
template <Float T> constexpr T next_up(T value) {
    if (is_nan(value) || value == infinity<T>)
        return value;
    if (value == 0)
        return from_bits(typename Layout<T>::Bits(1));
    auto bits = to_bits(value);
    return from_bits(static_cast<typename Layout<T>::Bits>(has_minus(value) ? bits - 1 : bits + 1));
}
template <Float T> constexpr T next_down(T value) { return -next_up(-value); }

// What is left of `a` after taking away `b` as often as possible. Exact, with the sign of `a`.
f64 fmod(f64 a, f64 b);
inline f32 fmod(f32 a, f32 b) { return static_cast<f32>(fmod(f64(a), f64(b))); }

// The square root, with at most 0.5 ulp.
template <Float T> inline T sqrt(T value) {
    if constexpr (core::Same<T, f32>)
        return __builtin_sqrtf(value);
    else
        return __builtin_sqrt(value);
}

}  // namespace math
