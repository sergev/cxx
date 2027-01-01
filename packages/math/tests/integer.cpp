import core;
import math;
import test;

using namespace core;

static_assert(math::count_ones(u8(0xf1)) == 5 && math::leading_zeros(u16(1)) == 15);
static_assert(math::trailing_zeros(0u) == 32 && math::bit_width(u128(1) << 100) == 101);

static test::Case bits{"bit operations", [] {
    test::equal(math::rotate_left(u8(0x81), 1), 3);
    test::equal(math::rotate_right(u8(0x81), 1), 0xc0);
    test::equal(math::rotate_left(u32(5), 32), 5u);
    test::equal(math::swap_bytes(u32(0x12345678)), 0x78563412u);
    test::equal(math::swap_bytes(u16(0x1234)), 0x3412);
    test::check(math::is_power_of_two(64u) && !math::is_power_of_two(0u) && !math::is_power_of_two(6u));
    test::equal(math::next_power_of_two(0u), 1u);
    test::equal(math::next_power_of_two(65u), 128u);
    test::equal(math::next_power_of_two(u8(128)), 128);
    test::check(!math::next_power_of_two(u8(129)));
}};

static test::Case limits{"checked and saturating operations", [] {
    test::equal(math::checked_add(100, 27), 127);
    test::check(!math::checked_add(i8(100), 28) && !math::checked_subtract(0u, 1));
    test::check(!math::checked_multiply(i64(1) << 62, 2));
    test::equal(math::saturating_add(i8(-100), -100), -128);
    test::equal(math::saturating_add(u8(200), 100), 255);
    test::equal(math::saturating_subtract(3u, 5), 0u);
    test::equal(math::saturating_subtract(i8(100), -100), 127);
    test::equal(math::saturating_multiply(i8(-20), 20), -128);
    test::equal(math::saturating_multiply(i8(-20), -20), 127);
    test::equal(math::magnitude(min_of<i32>), 2147483648u);
    test::equal(math::sign(-5), -1);
    test::equal(math::checked_power(3, 4), 81);
    test::equal(math::checked_power(-2, 31), min_of<i32>);
    test::equal(math::checked_power(0, 0), 1);
    test::check(!math::checked_power(3, 21) && !math::checked_power(-2, 32));
}};

static test::Case dividing{"division", [] {
    for (i32 a = -10; a <= 10; a++)
        for (i32 b = -4; b <= 4; b++) {
            if (b == 0)
                continue;
            i32 rest = math::modulo(a, b);
            test::equal(math::floor_divide(a, b) * b + rest, a);
            test::check(b > 0 ? rest >= 0 && rest < b : rest <= 0 && rest > b);
        }
    test::equal(math::modulo(min_of<i32>, -1), 0);
    test::panics([] { (void)math::modulo(1, 0); }, "division by zero");
    test::equal(math::gcd(12u, 18), 6u);
    test::equal(math::gcd(0u, 5), 5u);
    test::equal(math::lcm(4u, 6), 12u);
    test::check(!math::lcm(u8(200), 201));
    for (u32 n = 0; n < 1000; n++) {
        u32 root = math::integer_sqrt(n);
        test::check(root * root <= n && (root + 1) * (root + 1) > n);
    }
    test::equal(math::integer_sqrt(max_of<u64>), max_of<u32>);
}};
