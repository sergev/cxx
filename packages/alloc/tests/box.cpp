import core;
import alloc;
import test;

using alloc::Box;

namespace {

struct Counted {
    static inline int alive = 0;
    int value;
    explicit Counted(int v) : value(v) { alive++; }
    Counted(const Counted&) = delete;
    ~Counted() { alive--; }
};

}  // namespace

static test::Case ownership{"Box owns its object", [] {
    {
        auto a = Box<Counted>::make(5);
        test::equal(a->value, 5);
        Counted* address = &*a;
        auto b = core::move(a);
        test::equal(&*b, address);
        test::check(a.is_empty());
        test::panics([&] { (void)*a; }, "the Box is empty");
        a = Box<Counted>::make(6);
        test::equal(Counted::alive, 2);
        a = core::move(b);
        test::equal(Counted::alive, 1);
        test::equal(a->value, 5);
        a = Box<Counted>::from_leaked(a.leak());
        test::equal(Counted::alive, 1);
    }
    test::equal(Counted::alive, 0);
}};

namespace {

struct Animal {
    virtual ~Animal() = default;
    virtual int legs() const = 0;
};
struct Dog : Animal {
    Counted counted{1};
    char name[100] = {};
    int legs() const override { return 4; }
};

}  // namespace

static test::Case base_class{"Box of a base class", [] {
    {
        Box<Animal> animal = Box<Dog>::make();
        test::equal(animal->legs(), 4);
        test::equal(Counted::alive, 1);
    }
    test::equal(Counted::alive, 0);
}};
static_assert(!core::ConvertibleTo<Box<Counted>, Box<int>> && !core::Copyable<Box<int>>);

namespace {

struct alignas(128) Aligned {
    char data[200];
};

}  // namespace

static test::Case global_new{"new and delete", [] {
    auto* one = new Counted(3);
    test::equal(one->value, 3);
    delete one;
    auto* many = new int[1000];
    for (int i = 0; i < 1000; i++)
        many[i] = i;
    test::equal(many[999], 999);
    delete[] many;
    auto* aligned = new Aligned[3];
    test::check(reinterpret_cast<core::usize>(aligned) % 128 == 0);
    delete[] aligned;
    test::equal(Counted::alive, 0);
}};
