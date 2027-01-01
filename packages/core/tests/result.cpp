import core;
import test;

using namespace core;

namespace {

struct Failure {
    int code;
    bool operator==(const Failure&) const = default;
};

struct Point {
    int x, y;
};

}  // namespace
static_assert(Result<Point, Failure>(Point{1, 2})->y == 2 && Option<Point>(Point{1, 2})->y == 2);

namespace {

struct Tracked {
    static inline int alive = 0;
    int id;
    explicit Tracked(int i) : id(i) { alive++; }
    Tracked(Tracked&& other) : id(exchange(other.id, 0)) { alive++; }
    Tracked& operator=(Tracked&& other) {
        id = exchange(other.id, 0);
        return *this;
    }
    ~Tracked() { alive--; }
};

}  // namespace

static constexpr Result<int, Failure> half(int x) {
    if (x % 2)
        return Failure{x};
    return x / 2;
}

static_assert(half(4) && *half(4) == 2 && !half(3) && half(3).error().code == 3);
static_assert(half(3).value_or(9) == 9 && half(4).ok() == 2 && half(3).ok() == none);
static_assert(*half(4).map([](int x) { return x + 1; }) == 3);
static_assert(half(3).map_error([](Failure f) { return f.code * 2L; }).error() == 6);

static test::Case move_only{"Result of a type that cannot be copied", [] {
    {
        Result<Tracked, Failure> a = Tracked(7), b = Failure{1};
        test::equal(Tracked::alive, 1);
        b = move(a);
        test::equal(b->id, 7);
        a = Failure{2};
        test::equal(a.error().code, 2);
        Tracked inside = *move(b);
        test::equal(inside.id, 7);
    }
    test::equal(Tracked::alive, 0);
}};

static Result<void, Failure> accept(int x) {
    if (x < 0)
        return Failure{x};
    return {};
}

static test::Case without_value{"Result without a value", [] {
    test::check(bool(accept(1)));
    test::equal(accept(-1).error().code, -1);
    *accept(1);
    Result<void, Failure> copy = accept(-2);
    copy = accept(1);
    test::check(bool(copy));
}};

static test::Case references{"Result of a reference", [] {
    int x = 1;
    Result<int&, Failure> r = x;
    *r = 4;
    test::equal(x, 4);
    Result<int&, Failure> copy = r;
    test::equal(&*copy, &x);
}};

static test::Case wrong_use{"wrong side of a Result", [] {
    test::panics([] { (void)*half(3); }, "has an error, not a value");
    test::panics([] { (void)half(3).value(); }, "has an error, not a value");
    test::panics([] { (void)half(4).error(); }, "has a value, not an error");
}};

namespace {
// An error that owns something.
struct Costly {
    int code;
    explicit Costly(int c) : code(c) {}
    Costly(Costly&& other) = default;
    Costly& operator=(Costly&& other) = default;
    Costly clone() const { return Costly(code + 1); }
};
}  // namespace

static test::Case passing_on{"an error that cannot be copied is cloned", [] {
    auto inner = []() -> Result<int, Costly> { return Costly(1); };
    auto outer = [&]() -> Result<long, Costly> {
        auto r = inner();
        if (!r)
            return r.error();
        return *r;
    };
    test::equal(outer().error().code, 2);
    auto moving = [&]() -> Result<long, Costly> { return move(inner()).error(); };
    test::equal(moving().error().code, 1);
}};

// Without a clone() there is no way to copy it by accident.
static_assert(__is_constructible(Result<int, Costly>, const Costly&));
static_assert(!__is_constructible(Result<int, Tracked>, const Tracked&));

static_assert(Same<decltype(Option(5)), Option<int>> && Same<decltype(Option(Option(5))), Option<int>>);
static_assert(ConvertibleTo<const char (&)[3], Str> && !ConvertibleTo<const char*, Str>);
