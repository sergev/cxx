import core;
import random;
import test;

using namespace core;
using random::Generator;

static test::Case known{"the numbers of a seed", [] {
    Generator generator(42);
    for (u64 expected : {u64(0xd0764d4f4476689f), u64(0x519e4174576f3791),                         u64(0xfbe07cfb0c24ed8c), u64(0xb37d9f600cd835b8)})
        test::equal(generator.next(), expected);
    Generator a(7), b(7), c(8);
    test::equal(a.next(), b.next());
    test::not_equal(a.next(), c.next());
    test::not_equal(a.split().next(), a.next());
    test::not_equal(Generator::create().next(), Generator::create().next());
}};

// Checks that each of the results is about equally likely.
template <class F> static void check_even(u32 results, F function) {
    constexpr u32 each = 2000;
    u32 counts[100] = {};
    for (u32 i = 0; i < results * each; i++) {
        u64 result = function();
        if (result >= results)
            return test::fail("the number is out of range");
        counts[result]++;
    }
    for (u32 count : Span(counts).slice(0, results))
        test::check(count > each * 8 / 10 && count < each * 12 / 10);
}

static test::Case ranges{"below, in_range, real and chance", [] {
    Generator g(1);
    check_even(6, [&] { return g.below(6); });
    check_even(100, [&] { return g.below(100); });
    check_even(7, [&] { return u64(g.in_range(-3, 4) + 3); });
    check_even(10, [&] { return u64(g.real() * 10); });
    check_even(2, [&] { return u64(g.chance(0.5)); });
    test::equal(g.below(1), 0u);
    test::equal(g.in_range(u8(254), 255), 254);
}};

static test::Case extremes{"extreme ranges", [] {
    Generator g(2);
    bool negative = false, positive = false;
    for (int i = 0; i < 100; i++) {
        i64 n = g.in_range(min_of<i64>, max_of<i64>);
        negative |= n < 0;
        positive |= n > 0;
        test::check(!g.chance(0) && g.chance(1));
        // most numbers are rejected on the way to this limit
        test::check(g.below((u64(1) << 63) + 1) <= u64(1) << 63);
    }
    test::check(negative && positive);
    test::panics([&] { (void)g.below(0); });
    test::panics([&] { (void)g.in_range(5, 5); }, "the range is empty");
}};

static test::Case elements{"shuffle and choose", [] {
    Generator g(3);
    u32 order[3] = {0, 1, 2};
    check_even(6, [&] {
        g.shuffle(order);
        return order[0] * 2 + (order[1] > order[2]);
    });
    check_even(3, [&] { return *g.choose(order); });
    test::check(!g.choose(Span<u32>()));
}};

static test::Case secure{"Secure and fill", [] {
    random::Secure secure;
    test::not_equal(secure.next(), secure.next());
    check_even(10, [&] { return secure.below(10); });
    u8 bytes[11] = {}, more[11] = {};
    secure.fill(bytes);
    Generator(5).fill(more);
    int same = 0;
    for (int i = 0; i < 11; i++)
        same += bytes[i] == more[i];
    test::check(same < 6 && more[8] + more[9] + more[10] != 0);
}};
