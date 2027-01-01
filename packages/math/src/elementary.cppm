// Elementary functions.
export module math:elementary;

import core;
import :constants;

export namespace math {

// The accuracy is at most 0.51 ulp for f64: nearly always the best possible result. Exact results
// such as exp2(10), log10(1000) and cbrt(27) really are exact. Angles are in radians.
//
// The functions for f32 calculate with f64, and then round once more.

f64 exp(f64 x);    // e^x
f64 exp2(f64 x);   // 2^x
f64 exp_m1(f64 x); // e^x - 1, accurate also near 0
f64 ln(f64 x);     // the natural logarithm
f64 ln_1p(f64 x);  // ln(1 + x), accurate also near 0
f64 log2(f64 x);
f64 log10(f64 x);
// x^y. pow(x, 0) and pow(1, y) are always 1. NaN if x is negative and y is
// not an integer.
f64 pow(f64 x, f64 y);
// The cube root, also for negative numbers.
f64 cbrt(f64 x);
// The length of a vector, without overflow on the way.
f64 hypot(f64 x, f64 y);

// Exact also for the largest angles.
f64 sin(f64 x);
f64 cos(f64 x);
f64 tan(f64 x);
f64 asin(f64 x);
f64 acos(f64 x);
f64 atan(f64 x);
// The angle of the point (x, y), from -pi to pi. Note the order of the arguments.
f64 atan2(f64 y, f64 x);

f64 sinh(f64 x);
f64 cosh(f64 x);
f64 tanh(f64 x);
f64 asinh(f64 x);
f64 acosh(f64 x);
f64 atanh(f64 x);

#define FOR_F32(name) \
    inline f32 name(f32 x) { return static_cast<f32>(name(static_cast<f64>(x))); }
#define FOR_TWO_F32(name) \
    inline f32 name(f32 x, f32 y) { \
        return static_cast<f32>(name(static_cast<f64>(x), static_cast<f64>(y))); \
    }
FOR_F32(exp) FOR_F32(exp2) FOR_F32(exp_m1) FOR_F32(ln) FOR_F32(ln_1p) FOR_F32(log2) FOR_F32(log10)
FOR_F32(cbrt) FOR_F32(sin) FOR_F32(cos) FOR_F32(tan) FOR_F32(asin) FOR_F32(acos) FOR_F32(atan)
FOR_F32(sinh) FOR_F32(cosh) FOR_F32(tanh) FOR_F32(asinh) FOR_F32(acosh) FOR_F32(atanh)
FOR_TWO_F32(pow) FOR_TWO_F32(hypot) FOR_TWO_F32(atan2)
#undef FOR_F32
#undef FOR_TWO_F32

}  // namespace math
