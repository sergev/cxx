import core;
import test;

using namespace core;

namespace {

struct Point {
    i32 x, y;
};
void hash_to(Hasher& hasher, const Point& p) { hasher.add(p.x).add(p.y); }

struct Plain2 {};
enum class Color : u8 { red, green };

}  // namespace

static_assert(Hashable<i32> && Hashable<Str> && Hashable<char[4]> && Hashable<Color> &&
              Hashable<int*> && Hashable<bool> && Hashable<Point>);
static_assert(!Hashable<f64> && !Hashable<Plain2>);
static_assert(hash_of(Str("hello world")) != hash_of(Str("hello_world")));

static test::Case hashes{"hash_of", [] {
    test::equal(hash_of(Str("abc")), hash_of("abc"));
    test::equal(hash_of(Point{1, 2}), hash_of(Point{1, 2}));
    test::not_equal(hash_of(Point{1, 2}), hash_of(Point{2, 1}));
    test::not_equal(hash_of(u128(1) << 64), hash_of(u128(1)));
    test::not_equal(Hasher().add("a").add("b").finish(), Hasher().add("ab").add("").finish());
    // the compiler and the program agree, for every size
    constexpr Str text = "0123456789abcdefghij";
    constexpr u64 first = hash_of(text), second = hash_of(text.slice(0, 16));
    test::equal(hash_of(text), first);
    test::equal(hash_of(text.slice(0, 16)), second);
}};

static test::Case spread{"hashes are spread evenly", [] {
    // consecutive numbers, and numbers that differ only in the upper bits
    for (u32 shift : {0, 20, 40}) {
        static u32 buckets[256];
        for (u32& b : buckets)
            b = 0;
        for (u64 i = 0; i < 25600; i++)
            buckets[hash_of(i << shift) & 255]++;
        for (u32 b : buckets)
            test::check(b > 50 && b < 160);
    }
}};

static test::Case cloning{"clone", [] {
    struct Owner {
        int value;
        explicit Owner(int v) : value(v) {}
        Owner(Owner&&) = default;
        Owner clone() const { return Owner(value + 1); }
    };
    test::equal(clone(5), 5);
    test::equal(clone(Owner(5)).value, 6);
    Option<Owner> some = Owner(1);
    test::equal(some.clone()->value, 2);
    test::check(!Option<Owner>().clone());
    struct Fixed {
        Fixed(Fixed&&) = default;
    };
    static_assert(!Cloneable<Fixed> && !Cloneable<Option<Fixed>> && Cloneable<Option<Owner>>);
}};
