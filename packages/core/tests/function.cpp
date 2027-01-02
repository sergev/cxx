import core;
import test;

using namespace core;

static i32 apply(FunctionRef<i32(i32)> function, i32 value) { return function(value); }

static i32 triple(i32 n) { return 3 * n; }
static void forget(i32) {}

static test::Case references{"FunctionRef", [] {
    i32 calls = 0;
    test::equal(apply([&](i32 x) { calls++; return x + 1; }, 4), 5);
    auto twice = [](i32 x) { return x * 2; };
    test::equal(apply(twice, 4), 8);
    FunctionRef<i32(i32)> copy = twice, other = copy;
    test::equal(apply(triple, 5), 15);
    test::equal(apply(&triple, 5), 15);
    FunctionRef<void(i32)> nothing = forget;
    nothing(1);
    test::equal(other(5), 10);
    test::equal(calls, 1);
    struct MoveOnly {
        i32 value;
        MoveOnly(i32 v) : value(v) {}
        MoveOnly(MoveOnly&&) = default;
    };
    FunctionRef<MoveOnly(MoveOnly)> pass = [](MoveOnly m) { return MoveOnly(m.value + 1); };
    test::equal(pass(MoveOnly(1)).value, 2);
}};
