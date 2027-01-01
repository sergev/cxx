import core;
import text;
import fmt;
import test;

using core::Str, core::f32, core::f64, core::i32, core::i8, core::u128, core::u64, core::u8;
using fmt::format;

static test::Case plain{"text and braces", [] {
    test::equal(format("hello"), "hello");
    test::equal(format(""), "");
    test::equal(format("{}", "x"), "x");
    test::equal(format("a{}b{}c", 1, 2), "a1b2c");
    test::equal(format("{{}} {{{}}}", 5), "{} {5}");
}};

static test::Case types{"basic types", [] {
    test::equal(format("{} {} {}", Str("a"), text::String("b"), 'c'), "a b c");
    test::equal(format("{}", U'\u20ac'), "\u20ac");
    test::equal(format("{} {}", true, false), "true false");
    test::equal(format("{} {} {}", u8(200), i8(-128), core::usize(0)), "200 -128 0");
    test::equal(format("{}", core::max_of<u128>), "340282366920938463463374607431768211455");
    test::equal(format("{}", core::min_of<core::i128>), "-170141183460469231731687303715884105728");
    test::equal(format("{}", core::min_of<core::i64>), "-9223372036854775808");
    test::equal(format("{} {}", nullptr, reinterpret_cast<int*>(0xabc)), "0x0 0xabc");
    test::equal(format("{} {} {}", core::Option<int>(3), core::Option<int>(), core::none),
                "3 none none");
}};

static test::Case padding{"width and alignment", [] {
    test::equal(format("[{:5}] [{:5}]", "ab", 42), "[ab   ] [   42]");
    test::equal(format("[{:>5}] [{:<5}] [{:^5}]", "ab", 42, "ab"), "[   ab] [42   ] [ ab  ]");
    test::equal(format("[{:*^7}] [{:->4}]", "abc", 1), "[**abc**] [---1]");
    test::equal(format("[{:2}]", "abcdef"), "[abcdef]");
    test::equal(format("[{:3}]", "\u20ac"), "[\u20ac  ]");  // characters, not bytes
    test::equal(format("[{:5}] [{:5}] [{:3}]", true, -7, 'x'), "[true ] [   -7] [x  ]");
    test::equal(format("{:100}", "").size(), 100u);
    test::equal(format("{:<<3}{:}>3}", 1, 2), "1<<}}2");
}};

static test::Case integers{"options for integers", [] {
    test::equal(format("{:x} {:X} {:b} {:o}", 255, 255, 5, 8), "ff FF 101 10");
    test::equal(format("{:x}", -255), "-ff");
    test::equal(format("{:+} {:+} {:+}", 5, -5, 0), "+5 -5 +0");
    test::equal(format("{:05} {:05} {:+05}", 42, -42, 42), "00042 -0042 +0042");
    test::equal(format("{:08b}", 5), "00000101");
    test::equal(format("{:02x}{:02x}", 1, 254), "01fe");
    test::equal(format("{:b}", core::max_of<u128>).size(), 128u);
}};

static test::Case shortest{"floating-point numbers", [] {
    test::equal(format("{} {} {}", 1.0, 0.1, -2.5), "1.0 0.1 -2.5");
    test::equal(format("{} {}", 0.0, -0.0), "0.0 -0.0");
    test::equal(format("{} {}", 0.1f, 16777216.0f), "0.1 16777216.0");
    test::equal(format("{} {}", 1e15, 1234567890123456.0), "1000000000000000.0 1234567890123456.0");
    test::equal(format("{} {}", 1e16, 1.5e300), "1e16 1.5e300");
    test::equal(format("{} {} {}", 0.001, 0.0001, 0.00001234), "0.001 0.0001 1.234e-5");
    test::equal(format("{} {} {}", __builtin_inf(), -__builtin_inf(), __builtin_nan("")),
                "inf -inf nan");
    test::equal(format("{:e} {:e} {:e}", 1500.0, 1.0, 0.0), "1.5e3 1e0 0e0");
}};

static test::Case decimals{"floating-point numbers with options", [] {
    test::equal(format("{:.2} {:.0} {:.3}", 3.14159, 2.5, 1.0), "3.14 2 1.000");
    test::equal(format("{:.2} {:.2} {:.1}", 0.001, 9.999, 1e20), "0.00 10.00 100000000000000000000.0");
    test::equal(format("{:.2}", -0.001), "-0.00");
    test::equal(format("[{:8.2}] [{:<8.2}] [{:08.2}]", -3.14159, 3.14159, -3.14159),
                "[   -3.14] [3.14    ] [-0003.14]");
    test::equal(format("{:+.1} {:+}", 1.25, 1.0), "+1.2 +1.0");
    test::equal(format("[{:5}] [{:05}]", __builtin_inf(), -__builtin_inf()), "[  inf] [ -inf]");
}};

static test::Case round_trip{"floating-point numbers read back", [] {
    u64 random = 1;
    for (int i = 0; i < 3000; i++) {
        random = random * 6364136223846793005 + 1442695040888963407;
        f64 value = __builtin_bit_cast(f64, random ^ random >> 29);
        f32 narrow = __builtin_bit_cast(f32, core::u32(random >> 32));
        if (__builtin_isfinite(value))
            test::equal(*text::parse<f64>(format("{}", value)), value);
        if (__builtin_isfinite(narrow))
            test::equal(*text::parse<f32>(format("{}", narrow)), narrow);
    }
}};

namespace shapes {
struct Point {
    int x, y;
};
void format_to(fmt::Formatter& out, const Point& p) {
    out.print("({}, {})", p.x, p.y);
}
struct Line {
    Point from, to;
};
void format_to(fmt::Formatter& out, const Line& line) {
    out.print("{} -> {}", line.from, line.to);
}
struct Unknown {};
}  // namespace shapes

static test::Case custom{"types with format_to", [] {
    test::equal(format("{}", text::parse<int>("").error()), "the text is empty");
    test::equal(format("at {}!", shapes::Point{1, -2}), "at (1, -2)!");
    test::equal(format("{}", shapes::Line{{0, 0}, {3, 4}}), "(0, 0) -> (3, 4)");
    test::equal(format("{}", core::Option<shapes::Point>({5, 6})), "(5, 6)");
    test::equal(format("{:>8}|{:*<8}|", shapes::Point{1, 2}, shapes::Point{3, 4}), "  (1, 2)|(3, 4)**|");
    test::equal(format("{:>6}|{:3}|", core::Option<int>(), core::Option<int>(5)), "  none|  5|");
}};
static_assert(fmt::Formattable<int> && fmt::Formattable<shapes::Point> && fmt::Formattable<char[4]>);
static_assert(fmt::Formattable<text::ParseError> && fmt::Formattable<text::InvalidUtf8>);
static_assert(fmt::Formattable<core::Option<Str>> && !fmt::Formattable<core::Option<shapes::Unknown>>);
static_assert(!fmt::Formattable<shapes::Unknown> && !fmt::Formattable<const char*>);

static test::Case appending{"append and write", [] {
    text::String s("a");
    fmt::append(s, "{}{}", 1, 'b');
    test::equal(s, "a1b");
    int pieces = 0;
    fmt::write({&pieces, [](void* count, Str) { ++*static_cast<int*>(count); }}, "x{}y{}", 1, 2);
    test::equal(pieces, 4);
}};

static test::Case lists{"lists", [] {
    int numbers[] = {1, 2, 3};
    test::equal(format("{}", numbers), "[1, 2, 3]");
    test::equal(format("{}", core::Span<const int>(numbers).slice(0, 1)), "[1]");
    test::equal(format("{}", core::Span<int>()), "[]");
    const core::Option<Str> names[] = {Str("a"), core::none};
    test::equal(format("{:>12}|", names), "   [a, none]|");
    shapes::Point points[] = {{1, 2}, {3, 4}};
    test::equal(format("{}", points), "[(1, 2), (3, 4)]");
}};
static_assert(!fmt::Formattable<shapes::Unknown[2]> && !fmt::Formattable<core::Span<shapes::Unknown>>);

static test::Case width_arguments{"a width from an argument", [] {
    test::equal(format("[{:{}}] [{:>{}}]", "a", 3, "b", core::u8(2)), "[a  ] [ b]");
    test::equal(format("[{:*^{}}] [{:0{}}] {}", "a", 5, 7, 3, "x"), "[**a**] [007] x");
    test::equal(format("[{:{}.1}]", 2.0, 5), "[  2.0]");
    test::equal(format("[{:{}}]", "abc", -5), "[abc]");
}};

static test::Case byte_counts{"ByteCount", [] {
    struct {
        u64 count;
        Str text;
    } cases[] = {{0, "0 bytes"},          {1, "1 byte"},         {999, "999 bytes"},
                 {1000, "1.0 KB"},        {1549, "1.5 KB"},      {999'949, "999.9 KB"},
                 {999'950, "1.0 MB"},     {20'000'000, "20.0 MB"}, {core::max_of<u64>, "18.4 EB"}};
    for (auto& [count, text] : cases)
        test::equal(format("{}", fmt::ByteCount{count}), text);
    test::equal(format("{:>8}", fmt::ByteCount{5000}), "  5.0 KB");
}};
