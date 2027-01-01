import core;
import test;

using namespace core;

namespace {

// Counts how many of its objects exist. Can be moved but not copied.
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

static_assert(TriviallyCopyable<Option<int>> && !Copyable<Option<Tracked>>);
static_assert(*Option<int>(3) == 3 && !Option<int>() && Option<int>(none) == none);
static_assert(Option<int>(3) == 3 && Option<int>(3) != Option<int>(4) && Option<int>() != 3);
static_assert(Option<int>(3).value_or(5) == 3 && Option<int>().value_or(5) == 5);
static_assert(*Option<int>(3).map([](int x) { return x * 2L; }) == 6);

static test::Case move_only{"Option of a type that cannot be copied", [] {
    {
        Option<Tracked> a = Tracked(7);
        Option<Tracked> b = move(a);
        test::equal(b->id, 7);
        test::equal(Tracked::alive, 2);
        a = move(b);
        test::equal(a->id, 7);
        Option<Tracked> c = a.take();
        test::check(!a);
        test::equal((*c).id, 7);
        c.emplace(8);
        test::equal(c->id, 8);
        Tracked inside = *move(c);
        test::equal(inside.id, 8);
    }
    test::equal(Tracked::alive, 0);
}};

static test::Case references{"Option of a reference", [] {
    int x = 1, y = 2;
    Option<int&> r = x;
    *r = 5;
    test::equal(x, 5);
    r = y;  // refers to another object, does not assign to x
    test::equal(x, 5);
    test::equal(&*r, &y);
    test::equal(Option<int&>().value_or(x), 5);
    test::check(r.take() && !r);
}};

static test::Case chains{"functions on an Option", [] {
    auto half = [](int x) -> Option<int> { return x % 2 ? Option<int>() : x / 2; };
    test::equal(Option<int>(8).and_then(half).and_then(half), 2);
    test::equal(Option<int>(6).and_then(half).and_then(half), none);
    int x = 3;
    Option<int&> r = Option<int*>(&x).map([](int* p) -> int& { return *p; });
    test::equal(&*r, &x);
}};

static test::Case empty{"value of an empty Option", [] {
    Option<int> nothing;
    Option<int&> no_reference;
    test::panics([&] { (void)*nothing; }, "the Option has no value");
    test::panics([&] { (void)nothing.value(); }, "the Option has no value");
    test::panics([&] { (void)*no_reference; }, "the Option has no value");
}};
