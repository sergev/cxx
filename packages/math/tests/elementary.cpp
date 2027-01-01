import core;
import io;
import math;
import test;

using namespace core;
using math::infinity, math::nan;

namespace {

using Function = f64 (*)(f64);

void check(Str name, f64 x, f64 result, f64 expected) {
    if (math::to_bits(result) != math::to_bits(expected) &&
        !(math::is_nan(result) && math::is_nan(expected))) {
        io::println("{}({}) is {}, not {}", name, x, result, expected);
        test::fail("a wrong result");
    }
}

void test_function(Str name, Function function, std::initializer_list<f64[2]> values) {
    for (auto& [x, expected] : values)
        check(name, x, function(x), expected);
}

}  // namespace

// The nearest floating-point numbers to the exact results, which were calculated with mpmath.
static test::Case values{"values of elementary functions", [] {
    test_function("exp", math::exp, {
        {1.0, 0x1.5bf0a8b145769p+1},
        {-1.0, 0x1.78b56362cef38p-2},
        {0.1, 0x1.1aec7b35a00d4p+0},
        {700.5, 0x1.8625c7d4f56c2p+1010},
        {-740.25, 0x0.0000000000042p-1022}});
    test_function("exp2", math::exp2, {
        {0.5, 0x1.6a09e667f3bcdp+0},
        {-1074.0, 0x0.0000000000001p-1022},
        {1023.75, 0x1.ae89f995ad3adp+1023}});
    test_function("exp_m1", math::exp_m1, {
        {1e-05, 0x1.4f8bc681cdfb6p-17},
        {1.0, 0x1.b7e151628aed3p+0},
        {-3.0, -0x1.e6824f33314f5p-1}});
    test_function("ln", math::ln, {
        {2.0, 0x1.62e42fefa39efp-1},
        {0.1, -0x1.26bb1bbb55515p+1},
        {1e-310, -0x1.64e69394d9508p+9},
        {1.0000001, 0x1.ad7f2847b6492p-24}});
    test_function("ln_1p", math::ln_1p, {
        {1e-05, 0x1.4f8aea9ae7317p-17},
        {-0.75, -0x1.62e42fefa39efp+0},
        {10.0, 0x1.32ee3b77f374cp+1}});
    test_function("log2", math::log2, {
        {3.0, 0x1.95c01a39fbd68p+0},
        {1e+300, 0x1.f24a09f1a8b89p+9}});
    test_function("log10", math::log10, {
        {2.0, 0x1.34413509f79ffp-2},
        {5e-324, -0x1.434e6420f4374p+8}});
    test_function("cbrt", math::cbrt, {
        {2.0, 0x1.428a2f98d728bp+0},
        {-0.001, -0x1.999999999999ap-4},
        {1e-320, 0x1.94c7f15ef7ddfp-355}});
    test_function("sin", math::sin, {
        {1.0, 0x1.aed548f090ceep-1},
        {-3.0, -0x1.210386db6d55bp-3},
        {1e+22, -0x1.b453ab76bf397p-1},
        {3.141592653589793, 0x1.1a62633145c07p-53},
        {100000.0, 0x1.24daa9c527e96p-5},
        {1.7976931348623157e+308, 0x1.452fc98b34e97p-8}});
    test_function("cos", math::cos, {
        {1.0, 0x1.14a280fb5068cp-1},
        {1.5707963267948966, 0x1.1a62633145c07p-54},
        {1e+22, 0x1.0be2cef01c8f4p-1},
        {-50000.0, -0x1.24e6a56dfd385p-6}});
    test_function("tan", math::tan, {
        {1.0, 0x1.8eb245cbee3a6p+0},
        {1.5707963267948966, 0x1.d02967c31cdb5p+53},
        {-1000000000.0, -0x1.4d8b249e3dba7p-1}});
    test_function("asin", math::asin, {
        {0.5, 0x1.0c152382d7366p-1},
        {-0.999, -0x1.86ac9ad18f803p+0}});
    test_function("acos", math::acos, {
        {0.5, 0x1.0c152382d7366p+0},
        {-0.999, 0x1.8c66280ae928ep+1},
        {0.99999999, 0x1.28950343cef55p-13}});
    test_function("atan", math::atan, {
        {1.0, 0x1.921fb54442d18p-1},
        {-0.3, -0x1.2a73a661eaf06p-2},
        {1000000000.0, 0x1.921fb53ff74e9p+0}});
    test_function("sinh", math::sinh, {
        {1.0, 0x1.2cd9fc44eb982p+0},
        {0.001, 0x1.0624e00c1c9e3p-10},
        {-710.4, -0x1.da98a7371610bp+1023}});
    test_function("cosh", math::cosh, {
        {1.0, 0x1.8b07551d9f550p+0},
        {0.001, 0x1.000008637bdc1p+0},
        {710.4, 0x1.da98a7371610bp+1023}});
    test_function("tanh", math::tanh, {
        {0.5, 0x1.d9353d7568af3p-2},
        {-0.01, -0x1.47ab48ae4595ep-7},
        {5.0, 0x1.fff419668df11p-1}});
    test_function("asinh", math::asinh, {
        {1.0, 0x1.c34366179d427p-1},
        {-0.001, -0x1.0624da5218b95p-10},
        {1e+200, 0x1.cd35cd6cad20fp+8}});
    test_function("acosh", math::acosh, {
        {1.0001, 0x1.cf67d7ec0d4e5p-7},
        {2.0, 0x1.5124271980435p+0},
        {1e+200, 0x1.cd35cd6cad20fp+8}});
    test_function("atanh", math::atanh, {
        {0.5, 0x1.193ea7aad030bp-1},
        {-0.001, -0x1.0624e2e91ed17p-10},
        {0.9999999, 0x1.0cfad9b61ff69p+3}});
}};

static test::Case exact{"results that must be exact", [] {
    f64 power = 1;
    for (i32 i = 0; i <= 22; i++, power *= 10) {
        test::equal(math::log10(power), f64(i));
        test::equal(math::pow(10.0, f64(i)), power);
    }
    for (i32 i = -1074; i < 1024; i++) {
        test::equal(math::log2(math::scale(1.0, i)), f64(i));
        test::equal(math::exp2(f64(i)), math::scale(1.0, i));
    }
    for (i32 i = 1; i < 200; i++) {
        test::equal(math::cbrt(f64(i * i * i)), f64(i));
        test::equal(math::hypot(3.0 * i, 4.0 * i), 5.0 * i);
        test::equal(math::pow(f64(i), 3.0), f64(i * i * i));
    }
    test::equal(math::hypot(3e300, 4e300), 5e300);
}};

static test::Case special{"special values", [] {
    constexpr f64 inf = infinity<f64>, no = nan<f64>, half_pi = math::pi<f64> / 2;
    test_function("exp", math::exp, {{0, 1}, {-0.0, 1}, {inf, inf}, {-inf, 0}, {710, inf}, {-746, 0}});
    test_function("exp2", math::exp2, {{inf, inf}, {-inf, 0}, {1024, inf}, {-1080, 0}});
    test_function("exp_m1", math::exp_m1, {{0, 0}, {-0.0, -0.0}, {inf, inf}, {-inf, -1}, {800, inf}});
    for (Function function : {Function(math::ln), Function(math::log2), Function(math::log10)})
        test_function("log", function, {{1, 0}, {0, -inf}, {-0.0, -inf}, {inf, inf}, {-1, no}, {-inf, no}});
    test_function("ln_1p", math::ln_1p, {{0, 0}, {-0.0, -0.0}, {-1, -inf}, {-2, no}, {inf, inf}});
    test_function("cbrt", math::cbrt, {{0, 0}, {-0.0, -0.0}, {inf, inf}, {-inf, -inf}, {-27, -3}});
    test_function("sin", math::sin, {{0, 0}, {-0.0, -0.0}, {inf, no}});
    test_function("cos", math::cos, {{0, 1}, {inf, no}});
    test_function("tan", math::tan, {{0, 0}, {-0.0, -0.0}, {-inf, no}});
    test_function("asin", math::asin, {{0, 0}, {-0.0, -0.0}, {1, half_pi}, {-1, -half_pi}, {1.1, no}});
    test_function("acos", math::acos, {{0, half_pi}, {1, 0}, {-1, math::pi<f64>}, {-1.1, no}});
    test_function("atan", math::atan, {{-0.0, -0.0}, {inf, half_pi}, {-inf, -half_pi}});
    test_function("sinh", math::sinh, {{-0.0, -0.0}, {inf, inf}, {-800, -inf}});
    test_function("cosh", math::cosh, {{0, 1}, {-inf, inf}, {800, inf}});
    test_function("tanh", math::tanh, {{-0.0, -0.0}, {inf, 1}, {-30, -1}});
    test_function("asinh", math::asinh, {{-0.0, -0.0}, {inf, inf}, {-inf, -inf}});
    test_function("acosh", math::acosh, {{1, 0}, {0.9, no}, {inf, inf}});
    test_function("atanh", math::atanh, {{-0.0, -0.0}, {1, inf}, {-1, -inf}, {2, no}});
    for (Function function : std::initializer_list<Function>{
                          math::exp, math::exp2, math::exp_m1, math::ln, math::ln_1p, math::log2,
                          math::log10, math::cbrt, math::sin, math::cos, math::tan, math::asin,
                          math::acos, math::atan, math::sinh, math::cosh, math::tanh, math::asinh,
                          math::acosh, math::atanh})
        test_function("function", function, {{no, no}});

    for (auto& [x, y, expected] : std::initializer_list<f64[3]>{
             {no, 0, 1}, {1, no, 1}, {2, no, no}, {no, 1, no}, {-8, 3, -512}, {-8, 1.0 / 3, no},
             {0, -1, inf}, {-0.0, -1, -inf}, {-0.0, 3, -0.0}, {-0.0, 2, 0}, {-0.0, -0.5, inf},
             {inf, 2, inf}, {inf, -1, 0}, {-inf, 3, -inf}, {-inf, -3, -0.0}, {-1, inf, 1},
             {0.5, inf, 0}, {0.5, -inf, inf}, {2, 1e300, inf}, {-2, 1025, -inf}, {-2, -1077, -0.0},
             {1 + 0x1p-52, 1e300, inf}, {2, -1074, 0x1p-1074}})
        check("pow", x, math::pow(x, y), expected);
    for (auto& [y, x, expected] : std::initializer_list<f64[3]>{
             {0, 1, 0}, {-0.0, 1, -0.0}, {0, -1, math::pi<f64>}, {-0.0, -0.0, -math::pi<f64>},
             {1, 0, half_pi}, {-1, -0.0, -half_pi}, {inf, inf, half_pi / 2}, {1, inf, 0},
             {1, -inf, math::pi<f64>}, {inf, 1, half_pi}, {1, 1, half_pi / 2}, {-1, 1, -half_pi / 2},
             {1e-320, 1e10, 0}, {no, 1, no}, {1e-300, -1e300, math::pi<f64>}})
        check("atan2", y, math::atan2(y, x), expected);
    check("hypot", inf, math::hypot(inf, no), inf);
    check("hypot", 0, math::hypot(0.0, -3.0), 3);
}};

// The results must be the same on every system, so this compares all their bits with those
// from the system where the accuracy was measured.
static test::Case repeatable{"results do not depend on the system", [] {
    u64 state = 1;
    Hasher hasher;
    for (i32 i = 0; i < 20000; i++) {
        state = state * 6364136223846793005 + 1442695040888963407;
        f64 small = f64(state >> 11) * 0x1p-53, x = math::scale(small + 0.5, i % 100 - 50);
        f64 y = small * 200;
        y -= 100;  // a separate step: the compiler may combine it with the multiplication
        for (f64 r : {math::exp(y), math::exp2(y), math::exp_m1(y), math::ln(x), math::ln_1p(x),
                      math::log2(x), math::log10(x), math::pow(x, y / 10), math::cbrt(x),
                      math::hypot(x, small), math::sin(x), math::cos(x), math::tan(x),
                      math::asin(small), math::acos(small), math::atan(x), math::atan2(x, y),
                      math::sinh(y), math::cosh(y), math::tanh(y / 50), math::asinh(x),
                      math::acosh(1 + x), math::atanh(small), math::fmod(y, x), math::sqrt(x)})
            hasher.add(math::to_bits(r));
    }
    test::equal(hasher.finish(), 18176319084389559801u);
}};

static test::Case single{"f32", [] {
    test::equal(math::exp(1.0f), 2.71828183f);
    test::equal(math::sin(0.5f), 0.47942554f);
    test::equal(math::pow(2.0f, 0.5f), math::sqrt_2<f32>);
    test::equal(math::ln(math::max_finite<f32>), 88.7228391f);
}};
