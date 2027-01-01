// Constants, rounded to the nearest value of the type: math::pi<f64>.
export module math:constants;

import core;

export namespace math {

using core::f32, core::f64, core::Float;

template <Float T> inline constexpr T pi = static_cast<T>(3.14159265358979323846);
template <Float T> inline constexpr T tau = static_cast<T>(6.28318530717958647693);  // 2 pi
template <Float T> inline constexpr T e = static_cast<T>(2.71828182845904523536);
template <Float T> inline constexpr T ln_2 = static_cast<T>(0.693147180559945309417);
template <Float T> inline constexpr T ln_10 = static_cast<T>(2.30258509299404568402);
template <Float T> inline constexpr T sqrt_2 = static_cast<T>(1.41421356237309504880);

template <Float T> inline constexpr T infinity = static_cast<T>(__builtin_inf());
template <Float T> inline constexpr T nan = static_cast<T>(__builtin_nan(""));

// The largest finite number, and the smallest positive one with full accuracy.
template <Float T> inline constexpr T max_finite =
    static_cast<T>(core::Same<T, f32> ? 0x1.fffffep127 : 0x1.fffffffffffffp1023);
template <Float T> inline constexpr T smallest_normal =
    static_cast<T>(core::Same<T, f32> ? 0x1p-126 : 0x1p-1022);
// The distance from 1 to the next larger number.
template <Float T> inline constexpr T epsilon =
    static_cast<T>(core::Same<T, f32> ? 0x1p-23 : 0x1p-52);

}  // namespace math
