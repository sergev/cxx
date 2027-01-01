// The elementary functions calculate with `Wide` numbers and round once at the end. Each one
// first reduces the argument to a small range, with the help of tables, where a few terms of the
// Taylor series are enough. Only the first ones need to be wide.
module math;

import core;

#pragma STDC FP_CONTRACT OFF

using core::u128;

namespace math {

// Below this, the first term of a series is enough if the next one contains x^3. If it contains
// x^2, two are enough.
static constexpr f64 tiny = 0x1p-30;

// Returns number * 2^exponent, rounded only once.
static f64 finish(Wide number, i32 exponent) {
    Wide n = quick_sum(number.high, number.low);
    if (exponent + split(n.high).exponent > -1022)
        return scale(n.high, exponent);
    // The result has fewer digits. Adding a larger number, whose last digit has the value of the
    // smallest number that exists, drops the others.
    if (exponent < -1200)
        return 0 * n.high;
    f64 large = copy_sign(scale(1.0, -1022 - exponent), n.high);
    Wide sum = quick_sum(large, number.high);
    return scale((sum.high + (sum.low + number.low)) - large, exponent);
}

// Exponential functions

// e^x = 2^exponent * (base + base * rest)
struct Exponential {
    i32 exponent;
    Wide base;
    Wide rest;  // e^r - 1, where r is at most ln(2) / 64
};

// For |x| up to 800.
static Exponential exponential(Wide x) {
    f64 n = round_even(x.high * (32 * wide_1_ln_2.high));
    Wide r = exact_sum(x.high - n * ln_2_32[0], -n * ln_2_32[1]);
    r = r + (x.low - n * ln_2_32[2]);
    f64 y = r.high;
    f64 tail = y * y * y *
               (1.0 / 6 + y * (1.0 / 24 + y * (1.0 / 120 + y * (1.0 / 720 + y * (1.0 / 5040)))));
    Wide rest = r + times(r * r, 0.5) + tail;
    i32 i = static_cast<i32>(n);
    return {i >> 5, exp_table[i & 31], rest};
}

static f64 finish(const Exponential& e) {
    return finish(e.base + e.base * e.rest, e.exponent);
}

// e^x - 1 with its full accuracy, for |x| up to 700.
static Wide wide_exp_m1(Wide x) {
    Exponential e = exponential(x);
    if (e.exponent == 0 && e.base.high == 1)
        return e.rest;
    return times(e.base + e.base * e.rest, scale(1.0, e.exponent)) + -1.0;
}

f64 exp(f64 x) {
    if (is_nan(x))
        return x;
    if (x > 710)
        return infinity<f64>;
    if (x < -746)
        return 0;
    return finish(exponential({x, 0}));
}

f64 exp2(f64 x) {
    if (is_nan(x))
        return x;
    if (x >= 1024)
        return infinity<f64>;
    if (x < -1076)
        return 0;
    return finish(exponential(wide_ln_2 * x));
}

f64 exp_m1(f64 x) {
    if (abs(x) < tiny)
        return x == 0 ? x : x + x * x / 2;  // keeps the sign of -0
    if (!(x < 710))
        return x > 0 ? infinity<f64> : x;
    if (x < -40)
        return -1;
    Exponential e = exponential({x, 0});
    if (e.exponent > 1000)
        return finish(e);
    return wide_exp_m1({x, 0}).high;
}

// Logarithms

// For positive finite numbers.
static Wide wide_ln(f64 x) {
    // x = 2^k * m with m from 1 to 2, and m is close to f = 1 + i/64
    auto [fraction, k] = split(x);
    f64 m = fraction * 2;
    k--;
    i32 i = static_cast<i32>((m - 1) * 64 + 0.5);
    if (i == 64) {
        i = 0;
        m /= 2;
        k++;
    }
    f64 f = 1 + i / 64.0;
    // ln(m / f) = 2 atanh((m - f) / (m + f))
    Wide s = Wide{m - f, 0} / exact_sum(m, f);
    f64 y = s.high * s.high;
    f64 tail = s.high * y * (1.0 / 3 + y * (1.0 / 5 + y * (1.0 / 7 + y * (1.0 / 9))));
    Wide result = times(s + tail, 2);
    if (i != 0)
        result = log_table[i] + result;
    if (k != 0)
        result = exact_sum(k * ln_2_parts[0], k * ln_2_parts[1]) + result;
    return result;
}

// ln(1 + x) with its full accuracy, for x > -1.
static Wide wide_ln_1p(Wide x) {
    Wide sum = exact_sum(1, x.high);
    sum = quick_sum(sum.high, sum.low + x.low);
    f64 rest = sum.low / sum.high;
    return wide_ln(sum.high) + (rest - rest * rest / 2);
}

// The results that all logarithms have in common. Returns false for the other arguments.
static bool is_special_ln(f64 x, f64& result) {
    if (x > 0 && x < infinity<f64>)
        return false;
    result = x == 0 ? -infinity<f64> : x < 0 ? nan<f64> : x;
    return true;
}

f64 ln(f64 x) {
    f64 special;
    return is_special_ln(x, special) ? special : wide_ln(x).high;
}

f64 log2(f64 x) {
    f64 special;
    return is_special_ln(x, special) ? special : (wide_ln(x) * wide_1_ln_2).high;
}

f64 log10(f64 x) {
    f64 special;
    return is_special_ln(x, special) ? special : (wide_ln(x) * wide_1_ln_10).high;
}

f64 ln_1p(f64 x) {
    if (abs(x) < tiny)
        return x - x * x / 2;
    f64 special;
    if (is_special_ln(1 + x, special))
        return special;
    return wide_ln_1p({x, 0}).high;
}

// Powers and roots

f64 pow(f64 x, f64 y) {
    if (x == 1 || y == 0)
        return 1;
    if (is_nan(x) || is_nan(y))
        return nan<f64>;
    bool integer = trunc(y) == y && is_finite(y);
    bool odd = integer && abs(y) < 0x1p53 && trunc(y / 2) != y / 2;
    f64 sign = has_minus(x) && odd ? -1 : 1;
    if (is_infinite(y)) {
        if (abs(x) == 1)
            return 1;
        return (abs(x) > 1) == (y > 0) ? infinity<f64> : 0;
    }
    if (x == 0 || is_infinite(x))
        return (x == 0) == (y > 0) ? sign * 0 : sign * infinity<f64>;
    if (x < 0 && !integer)
        return nan<f64>;
    Wide logarithm = wide_ln(abs(x));
    f64 estimate = logarithm.high * y;
    if (estimate > 710)
        return sign * infinity<f64>;
    if (estimate < -746)
        return sign * 0;
    return sign * finish(exponential(logarithm * y));
}

f64 cbrt(f64 x) {
    if (x == 0 || !is_finite(x))
        return x;
    auto [fraction, exponent] = split(abs(x));
    // Make the exponent a multiple of 3.
    i32 third = exponent >= 0 ? exponent / 3 : -((2 - exponent) / 3);
    f64 m = scale(fraction, exponent - 3 * third);
    f64 root = finish(exponential(wide_ln(m) * (1.0 / 3)));
    // One step of Newton's method doubles the number of digits.
    Wide square = exact_product(root, root);
    Wide rest = Wide{m, 0} - square * root;
    return copy_sign(scale(root + rest.high / (3 * square.high), third), x);
}

f64 hypot(f64 x, f64 y) {
    if (is_infinite(x) || is_infinite(y))
        return infinity<f64>;
    if (is_nan(x) || is_nan(y))
        return nan<f64>;
    x = abs(x);
    y = abs(y);
    if (x < y)
        core::swap(x, y);
    if (y == 0)
        return x;
    i32 exponent = split(x).exponent;
    if (exponent - split(y).exponent > 60)
        return x + y;
    x = scale(x, -exponent);
    y = scale(y, -exponent);
    Wide sum = exact_product(x, x) + exact_product(y, y);
    return finish(sqrt(sum), exponent);
}

// Angles

// x = n * pi/2 + rest, where only the last two bits of n are given.
struct Reduced {
    i32 quarter;
    Wide rest;
};

// For all finite numbers from 2^16 on.
static Reduced reduce_large(f64 x) {
    // x = m * 2^(exponent - 53). Multiply m by 192 bits of 2/pi, chosen so that what is before
    // them gives only multiples of 4.
    auto [fraction, exponent] = split(x);
    u64 m = static_cast<u64>(fraction * 0x1p53);
    u32 start = static_cast<u32>(exponent - 53 - 2 + 64);
    u32 word = start / 64, shift = start % 64;
    auto bits = [&](u32 i) {
        u64 high = two_over_pi[word + i];
        return shift == 0 ? high : high << shift | two_over_pi[word + i + 1] >> (64 - shift);
    };
    // The product, without what is above 192 bits. It is a fraction of 4.
    u128 low = u128(m) * bits(2);
    u128 middle = u128(m) * bits(1) + (low >> 64);
    u64 a = m * bits(0) + static_cast<u64>(middle >> 64);
    u64 b = static_cast<u64>(middle), c = static_cast<u64>(low);

    i32 quarter = static_cast<i32>(a >> 62);
    a = a << 2 | b >> 62;
    b = b << 2 | c >> 62;
    c <<= 2;
    bool minus = a >> 63;  // above a half: go to the next one, and subtract
    if (minus) {
        quarter++;
        c = -c;
        b = ~b + (c == 0);
        a = ~a + (c == 0 && b == 0);
    }
    Wide rest = exact_sum(static_cast<f64>(a >> 11) * 0x1p-53,
                          static_cast<f64>(a << 53 >> 11 | b >> 22) * 0x1p-106);
    rest = rest + static_cast<f64>(b << 42 >> 11 | c >> 33) * 0x1p-159;
    rest = rest * wide_pi_2;
    return {quarter & 3, minus ? -rest : rest};
}

static Reduced reduce(f64 x) {
    f64 size = abs(x);
    if (size < 0.785)
        return {0, {x, 0}};
    if (size >= 0x1p16) {
        Reduced result = reduce_large(size);
        return x > 0 ? result : Reduced{-result.quarter & 3, -result.rest};
    }
    f64 n = round_even(x * (2 / pi<f64>));
    Wide rest = exact_sum(x - n * pi_2_parts[0], -n * pi_2_parts[1]);
    rest = rest + -n * pi_2_parts[2];
    rest = rest + -n * pi_2_parts[3];
    return {static_cast<i32>(n) & 3, rest};
}

// For |x| up to pi/4, or a little more.
static Wide small_sin(Wide x) {
    Wide square = x * x, cube = square * x;
    f64 y = square.high;
    f64 tail = -1.0 / 5040 + y * (1.0 / 362880 + y * (-1.0 / 39916800 + y * (1.0 / 6227020800 +
               y * (-1.0 / 1307674368000 + y * (1.0 / 355687428096000 +
               y * (-1.0 / 121645100408832000))))));
    tail = cube.high * y * (1.0 / 120 + y * tail);
    return x + (-(cube * wide_1_6) + tail);
}

static Wide small_cos(Wide x) {
    Wide square = x * x, fourth = square * square;
    f64 y = square.high;
    f64 tail = 1.0 / 40320 + y * (-1.0 / 3628800 + y * (1.0 / 479001600 + y * (-1.0 / 87178291200 +
               y * (1.0 / 20922789888000 + y * (-1.0 / 6402373705728000 +
               y * (1.0 / 2432902008176640000))))));
    tail = fourth.high * y * (-1.0 / 720 + y * tail);
    return (times(square, -0.5) + 1.0) + (fourth * wide_1_24 + tail);
}

static Wide wide_sin(const Reduced& r) {
    Wide result = r.quarter & 1 ? small_cos(r.rest) : small_sin(r.rest);
    return r.quarter & 2 ? -result : result;
}

f64 sin(f64 x) {
    if (abs(x) < tiny)
        return x;
    if (!is_finite(x))
        return nan<f64>;
    return wide_sin(reduce(x)).high;
}

f64 cos(f64 x) {
    if (!is_finite(x))
        return nan<f64>;
    Reduced r = reduce(x);
    r.quarter++;
    return wide_sin(r).high;
}

f64 tan(f64 x) {
    if (abs(x) < tiny)
        return x;
    if (!is_finite(x))
        return nan<f64>;
    Reduced r = reduce(x);
    Wide sine = wide_sin(r);
    r.quarter++;
    return (sine / wide_sin(r)).high;
}

// The angle of a point with positive coordinates.
static Wide wide_atan2(Wide y, Wide x) {
    bool steep = y.high > x.high;
    if (steep)
        core::swap(x, y);
    // atan(y / x) = atan(c) + atan((y - c x) / (x + c y)) with c = i/32
    i32 i = static_cast<i32>(y.high / x.high * 32 + 0.5);
    f64 c = i / 32.0;
    Wide u = i == 0 ? y / x : (y - x * c) / (x + y * c);
    f64 z = u.high * u.high;
    f64 tail = u.high * z * (-1.0 / 3 + z * (1.0 / 5 + z * (-1.0 / 7 + z * (1.0 / 9 +
               z * (-1.0 / 11)))));
    Wide result = u + tail;
    if (i != 0)
        result = atan_table[i] + result;
    return steep ? wide_pi_2 - result : result;
}

f64 atan(f64 x) {
    if (abs(x) < tiny)
        return x;
    if (is_nan(x))
        return x;
    if (abs(x) > 0x1p60)
        return copy_sign(pi<f64> / 2, x);
    return copy_sign(wide_atan2({abs(x), 0}, {1, 0}).high, x);
}

f64 atan2(f64 y, f64 x) {
    if (is_nan(x) || is_nan(y))
        return nan<f64>;
    if (is_infinite(x) || is_infinite(y)) {
        // Only the direction counts.
        x = is_infinite(x) ? copy_sign(1.0, x) : copy_sign(0.0, x);
        y = is_infinite(y) ? copy_sign(1.0, y) : copy_sign(0.0, y);
    }
    if (y == 0)
        return copy_sign(has_minus(x) ? pi<f64> : 0, y);
    if (x == 0)
        return copy_sign(pi<f64> / 2, y);
    auto [x1, x_exponent] = split(abs(x));
    auto [y1, y_exponent] = split(abs(y));
    i32 difference = y_exponent - x_exponent;
    if (difference > 70)
        return copy_sign(pi<f64> / 2, y);
    if (difference < -70)
        return x > 0 ? y / x : copy_sign(pi<f64>, y);
    Wide result = wide_atan2({scale(y1, difference), 0}, {x1, 0});
    if (x < 0)
        result = wide_pi - result;
    return copy_sign(result.high, y);
}

// sqrt(1 - x^2)
static Wide other_side(f64 x) {
    return sqrt(exact_sum(1, -x) * exact_sum(1, x));
}

f64 asin(f64 x) {
    f64 size = abs(x);
    if (size < tiny)
        return x;
    if (!(size <= 1))
        return nan<f64>;
    if (size == 1)
        return copy_sign(pi<f64> / 2, x);
    return copy_sign(wide_atan2({size, 0}, other_side(size)).high, x);
}

f64 acos(f64 x) {
    f64 size = abs(x);
    if (!(size <= 1))
        return nan<f64>;
    if (size == 1)
        return x > 0 ? 0 : pi<f64>;
    if (size < 0x1p-70)
        return pi<f64> / 2;
    Wide result = wide_atan2(other_side(size), {size, 0});
    return (x > 0 ? result : wide_pi - result).high;
}

// Hyperbolic functions

f64 sinh(f64 x) {
    f64 size = abs(x);
    if (size < tiny)
        return x;
    if (is_nan(x))
        return x;
    if (size > 711)
        return copy_sign(infinity<f64>, x);
    if (size > 40) {
        Exponential e = exponential({size, 0});
        e.exponent--;
        return copy_sign(finish(e), x);
    }
    // (e^x - e^-x) / 2
    Wide y = wide_exp_m1({size, 0});
    return copy_sign(times(y + y / (y + 1.0), 0.5).high, x);
}

f64 cosh(f64 x) {
    f64 size = abs(x);
    if (is_nan(x))
        return x;
    if (size > 711)
        return infinity<f64>;
    Exponential e = exponential({size, 0});
    if (size > 40) {
        e.exponent--;
        return finish(e);
    }
    Wide y = times(e.base + e.base * e.rest, scale(1.0, e.exponent));
    return times(y + Wide{1, 0} / y, 0.5).high;
}

f64 tanh(f64 x) {
    f64 size = abs(x);
    if (size < tiny)
        return x;
    if (is_nan(x))
        return x;
    if (size > 20)
        return copy_sign(1.0, x);
    Wide y = wide_exp_m1({2 * size, 0});
    return copy_sign((y / (y + 2.0)).high, x);
}

f64 asinh(f64 x) {
    f64 size = abs(x);
    if (size < tiny)
        return x;
    if (!is_finite(x))
        return x;
    if (size > 0x1p30)  // ln(2 x), and the next term is 1 / (4 x^2)
        return copy_sign(((wide_ln(size) + wide_ln_2) + 0.25 / size / size).high, x);
    // ln(x + sqrt(x^2 + 1)) = ln(1 + x + x^2 / (1 + sqrt(x^2 + 1)))
    Wide square = exact_product(size, size);
    Wide rest = square / (sqrt(square + 1.0) + 1.0);
    return copy_sign(wide_ln_1p(rest + size).high, x);
}

f64 acosh(f64 x) {
    if (!(x >= 1))
        return nan<f64>;
    if (x == 1 || is_infinite(x))
        return x == 1 ? 0 : x;
    if (x > 0x1p30)
        return ((wide_ln(x) + wide_ln_2) + -0.25 / x / x).high;
    // ln(x + sqrt(x^2 - 1)) = ln(1 + t + sqrt(t^2 + 2 t)) with t = x - 1
    Wide t{x - 1, 0};
    return wide_ln_1p(sqrt(t * t + times(t, 2)) + t).high;
}

f64 atanh(f64 x) {
    f64 size = abs(x);
    if (size < tiny)
        return x;
    if (!(size <= 1))
        return nan<f64>;
    if (size == 1)
        return copy_sign(infinity<f64>, x);
    // ln((1 + x) / (1 - x)) / 2 = ln(1 + 2 x / (1 - x)) / 2
    Wide y = Wide{2 * size, 0} / exact_sum(1, -size);
    return copy_sign(times(wide_ln_1p(y), 0.5).high, x);
}

}  // namespace math
