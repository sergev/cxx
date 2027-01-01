module math;

import core;

namespace math {

f64 fmod(f64 a, f64 b) {
    if (b == 0 || !is_finite(a) || is_nan(b))
        return nan<f64>;
    if (is_infinite(b) || abs(a) < abs(b))
        return a;
    Parts<f64> x = split(abs(a)), y = split(abs(b));
    u64 rest = static_cast<u64>(x.fraction * 0x1p53), divisor = static_cast<u64>(y.fraction * 0x1p53);
    // Like division on paper, as many binary digits at a time as fit.
    i32 shift = x.exponent - y.exponent;
    rest %= divisor;
    while (shift > 0 && rest != 0) {
        i32 step = core::min(shift, 11);
        rest = (rest << step) % divisor;
        shift -= step;
    }
    return copy_sign(scale(static_cast<f64>(rest), y.exponent - 53), a);
}

}  // namespace math
