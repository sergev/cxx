import core;
import math;
import test;

using namespace core;
using math::infinity, math::nan;

static_assert(math::floor(-1.5) == -2 && math::ceil(-1.5) == -1 && math::trunc(-1.5) == -1);

static test::Case rounding{"rounding to integers", [] {
    struct {
        f64 value, trunc, floor, ceil, round, even;
    } cases[] = {
        {0, 0, 0, 0, 0, 0},         {0.4, 0, 0, 1, 0, 0},     {0.5, 0, 0, 1, 1, 0},
        {1.5, 1, 1, 2, 2, 2},       {2.5, 2, 2, 3, 3, 2},     {-0.5, 0, -1, 0, -1, 0},
        {-2.5, -2, -3, -2, -3, -2}, {-2.6, -2, -3, -2, -3, -3}, {1e300, 1e300, 1e300, 1e300, 1e300, 1e300},
        {0.49999999999999994, 0, 0, 1, 0, 0},
        {4503599627370495.5, 4503599627370495, 4503599627370495, 4503599627370496, 4503599627370496,
         4503599627370496},
    };
    for (auto& c : cases) {
        test::equal(math::trunc(c.value), c.trunc);
        test::equal(math::floor(c.value), c.floor);
        test::equal(math::ceil(c.value), c.ceil);
        test::equal(math::round(c.value), c.round);
        test::equal(math::round_even(c.value), c.even);
    }
    test::check(math::has_minus(math::trunc(-0.5)) && math::has_minus(math::ceil(-0.5)));
    test::check(math::is_nan(math::floor(nan<f64>)) && math::ceil(-infinity<f64>) == -infinity<f64>);
    test::equal(math::floor(-3.7f), -4.0f);
    test::equal(math::round(8388607.5f), 8388608.0f);
}};

static test::Case parts{"split and scale", [] {
    for (f64 x : {1.0, -0.75, 1e300, 5e-324, 1e-310, 123.456}) {
        auto [fraction, exponent] = math::split(x);
        test::check(math::abs(fraction) >= 0.5 && math::abs(fraction) < 1);
        test::equal(math::scale(fraction, exponent), x);
    }
    test::equal(math::split(0.0).exponent, 0);
    test::equal(math::scale(1.0, 2000), infinity<f64>);
    test::equal(math::scale(0x1p-1074, 2097), 0x1p1023);
    test::equal(math::scale(1.0, -5000), 0.0);
    test::equal(math::scale(0x1.0000000000001p0, -1074), 0x1p-1074);
    // would become 2 units if it were rounded twice
    test::equal(math::scale(0x1.7ffffffffffffp0, -1074), 0x1p-1074);
    test::equal(math::scale(3.0f, -150), 0x1p-148f);
    auto [fraction, exponent] = math::split(1e-40f);
    test::equal(math::scale(fraction, exponent), 1e-40f);
}};

static test::Case basics{"signs, neighbors and remainders", [] {
    test::equal(math::abs(-2.5), 2.5);
    test::check(!math::has_minus(math::abs(-0.0)));
    test::equal(math::copy_sign(3.0, -0.0), -3.0);
    test::check(math::is_infinite(-infinity<f32>) && !math::is_finite(nan<f64>) && math::is_finite(0.0));
    test::equal(math::next_up(1.0), 1 + math::epsilon<f64>);
    test::equal(math::next_up(0.0f), 0x1p-149f);
    test::equal(math::next_up(-0x1p-1074), 0.0);
    test::equal(math::next_down(1.0), 1 - 0x1p-53);
    test::equal(math::next_up(math::max_finite<f64>), infinity<f64>);
    test::equal(math::fmod(7.5, 2.0), 1.5);
    test::equal(math::fmod(-7.5, 2.0), -1.5);
    test::equal(math::fmod(1e300, 7.0), 1.0);
    test::equal(math::fmod(5.0, infinity<f64>), 5.0);
    test::check(math::is_nan(math::fmod(1.0, 0.0)) && math::is_nan(math::fmod(infinity<f64>, 1.0)));
    test::equal(math::fmod(0x1p-1070, 0x1.8p-1073), 0x1p-1074);
    test::equal(math::sqrt(2.0), math::sqrt_2<f64>);
}};
