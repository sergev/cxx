// Nothing here is exported. Numbers with twice the usual number of digits.
export module math:wide;

import core;

// The compiler must not combine a multiplication and an addition into one operation: this would
// change results, and not in the same way on every processor.
#pragma STDC FP_CONTRACT OFF

using core::f64, core::i32;

// The exact sum of two numbers, of which `low` is less than half an ulp of `high`. About 106
// binary digits.
struct Wide {
    f64 high, low;
};

// The exact sum, if |a| >= |b|.
inline Wide quick_sum(f64 a, f64 b) {
    f64 sum = a + b;
    return {sum, b - (sum - a)};
}
inline Wide exact_sum(f64 a, f64 b) {
    f64 sum = a + b, part = sum - a;
    return {sum, (a - (sum - part)) + (b - part)};
}
// The exact product, if it does not leave the range of normal numbers.
inline Wide exact_product(f64 a, f64 b) {
    f64 product = a * b;
#if defined(__aarch64__)
    return {product, __builtin_fma(a, b, -product)};
#else
    // Split both numbers into halves, whose products are exact.
    constexpr f64 splitter = 0x1p27 + 1;
    f64 t = splitter * a, a1 = t - (t - a), a2 = a - a1;
    t = splitter * b;
    f64 b1 = t - (t - b), b2 = b - b1;
    return {product, ((a1 * b1 - product) + a1 * b2 + a2 * b1) + a2 * b2};
#endif
}

inline Wide operator-(Wide a) { return {-a.high, -a.low}; }
inline Wide operator+(Wide a, f64 b) {
    Wide sum = exact_sum(a.high, b);
    return quick_sum(sum.high, sum.low + a.low);
}
inline Wide operator+(Wide a, Wide b) {
    Wide high = exact_sum(a.high, b.high), low = exact_sum(a.low, b.low);
    high = quick_sum(high.high, high.low + low.high);
    return quick_sum(high.high, high.low + low.low);
}
inline Wide operator-(Wide a, Wide b) { return a + -b; }
inline Wide operator*(Wide a, f64 b) {
    Wide product = exact_product(a.high, b);
    return quick_sum(product.high, product.low + a.low * b);
}
inline Wide operator*(Wide a, Wide b) {
    Wide product = exact_product(a.high, b.high);
    return quick_sum(product.high, product.low + (a.high * b.low + a.low * b.high));
}
inline Wide operator/(Wide a, Wide b) {
    f64 first = a.high / b.high;
    Wide rest = a - b * first;
    f64 second = rest.high / b.high;
    rest = rest - b * second;
    return quick_sum(first, second) + rest.high / b.high;
}
// For positive numbers.
inline Wide sqrt(Wide a) {
    f64 root = __builtin_sqrt(a.high);
    Wide rest = a - exact_product(root, root);
    return quick_sum(root, rest.high / (2 * root));
}
// Multiplies by a power of two.
inline Wide times(Wide a, f64 power) { return {a.high * power, a.low * power}; }
