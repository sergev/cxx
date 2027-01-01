import core;
import test;

using namespace core;

// Most of this is checked by the compiler.
static_assert(max_of<i8> == 127 && min_of<i8> == -128 && max_of<u8> == 255 && min_of<u8> == 0);
static_assert(max_of<i64> == 0x7fffffffffffffff && max_of<usize> == ~usize(0));
static_assert(max_of<i128> > 0 && min_of<i128> < 0);
static_assert(Integer<i32> && Integer<const u8> && Integer<i128> && !Integer<bool> && !Integer<char>);
static_assert(SignedInteger<i8> && !SignedInteger<u8> && UnsignedInteger<usize>);
static_assert(Character<char> && Character<char32_t> && !Character<u8>);
static_assert(Float<f64> && !Float<i32> && Number<f32>);
static_assert(Same<Plain<const int&>, int> && Same<Decay<int[3]>, int*>);
static_assert(Same<Conditional<true, int, char>, int> && Same<Conditional<false, int, char>, char>);
static_assert(ConvertibleTo<int, long> && !ConvertibleTo<int*, int>);
static_assert(min(3, 2) == 2 && max(3, 2) == 3 && min(usize(1), 2) == 1);

namespace {

struct MoveOnly {
    MoveOnly() = default;
    MoveOnly(MoveOnly&&) = default;
    MoveOnly& operator=(MoveOnly&&) = default;
};

}  // namespace
static_assert(Movable<MoveOnly> && !Copyable<MoveOnly> && Copyable<int>);

namespace {

struct Base {};
struct Derived : Base {};

}  // namespace
static_assert(DerivedFrom<Derived, Base> && !DerivedFrom<Base, Derived>);

static_assert(Callable<int (*)(int), int> && !Callable<int (*)(int), Base>);
static_assert(Same<CallResult<long (*)(int), int>, long>);

static test::Case swap_and_exchange{"swap and exchange", [] {
    int a = 1, b = 2;
    swap(a, b);
    test::equal(a, 2);
    test::equal(exchange(a, 5), 2);
    test::equal(a, 5);
}};
