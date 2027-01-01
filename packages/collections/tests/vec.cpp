import collections;
import core;
import test;
import text;

using core::Span, core::Str, core::usize;
using collections::Vec;
using text::String;

namespace {

// Counts the objects that exist, to find leaks and objects that are destroyed twice.
struct Counted {
    static inline int alive = 0;
    int value;
    Counted(int v) : value(v) { alive++; }
    Counted(const Counted& other) : value(other.value) { alive++; }
    Counted(Counted&& other) : value(other.value) {
        other.value = -1;
        alive++;
    }
    Counted& operator=(Counted&& other) {
        value = other.value;
        return *this;
    }
    ~Counted() { alive--; }
    friend bool operator==(const Counted& a, const Counted& b) { return a.value == b.value; }
};

// A Vec may contain the type that it is a member of.
struct Tree {
    int value;
    Vec<Tree> children;
};

}  // namespace

static test::Case basics{"Vec: push, pop and index", [] {
    Vec<int> v;
    test::check(v.is_empty() && !v.pop() && !v.first() && !v.last());
    for (int i = 0; i < 100; i++)
        test::equal(v.push(i), i);
    test::equal(v.size(), 100u);
    test::equal(v[99], 99);
    test::equal(*v.first(), 0);
    test::equal(*v.last(), 99);
    test::equal(*v.pop(), 99);
    v[0] = 7;
    int sum = 0;
    for (int x : v)
        sum += x;
    test::equal(sum, 7 + 98 * 99 / 2);
    test::equal(v.slice(1, 3)[1], 2);
    test::panics([&] { v[99]++; }, "index 99");
    test::panics([&] { (void)v.slice(5, 4); });
}};

static test::Case equality{"Vec: lists, clone and ==", [] {
    Vec<int> v{1, 2, 3}, w = v.clone();
    test::check(v == w);
    w.push(4);
    test::check(!(v == w));
    test::check(Vec<int>::filled(3, 9) == Vec<int>{9, 9, 9});
    auto texts = Vec<String>::of(String("a"), String("b"));
    test::check(texts.clone() == texts);
    Span<const int> view = v;
    test::equal(view.size(), 3u);
    Vec<int> moved = core::move(v);
    test::check(v.is_empty() && moved.size() == 3);
    moved = Vec<int>{5};
    test::equal(moved.size(), 1u);
    Tree tree{1, {}};
    tree.children.push(Tree{2, {}});
    test::equal(tree.children[0].value, 2);
}};

static test::Case changes{"Vec: insert and remove", [] {
    {
        Vec<Counted> v;
        for (int i = 0; i < 10; i++)
            v.insert(0, i);  // 9 ... 0
        v.insert(10, 100);
        test::equal(v[0].value, 9);
        test::equal(v[10].value, 100);
        test::equal(v.take(0).value, 9);
        test::equal(v.take_unordered(0).value, 8);
        test::equal(v[0].value, 100);
        test::equal(v.take_unordered(8).value, 0);
        // now 100 7 6 5 4 3 2 1
        v.retain([](const Counted& c) { return c.value % 2 == 1; });
        test::check(v == Vec<Counted>{7, 5, 3, 1});
        v.remove_range(1, 3);
        test::check(v == Vec<Counted>{7, 1});
        v.resize(4, v[1]);
        test::check(v == Vec<Counted>{7, 1, 1, 1});
        v.append(v);
        test::equal(v.size(), 8u);
        v.append(Vec<Counted>{2, 3});
        test::equal(v.last()->value, 3);
        v.truncate(9);
        v.truncate(20);
        test::equal(v.size(), 9u);
        test::equal(Counted::alive, 9);
        test::panics([&] { v.insert(10, 0); });
        Counted::alive = 9;  // the panic leaked its argument
        test::panics([&] { (void)v.take(9); });
    }
    test::equal(Counted::alive, 0);
}};

static test::Case aliases{"Vec: adding its own elements", [] {
    auto v = Vec<String>::of(String("first"));
    Vec<int> w{1};
    for (int i = 0; i < 20; i++) {
        v.emplace(v[0].as_str());  // constructs a String from a Str inside the Vec
        w.push(w[0]);
        w.append(w.slice(0, 1));
    }
    for (Str s : v)
        test::equal(s, "first");
    test::equal(w.size(), 41u);
    test::equal(w[40], 1);
}};

static test::Case rest{"slice_from", [] {
    Vec<int> numbers{1, 2, 3};
    numbers.slice_from(1)[0] = 5;
    const auto& same = numbers;
    test::equal(same.slice_from(1), Vec<int>{5, 3}.slice_from(0));
    test::check(numbers.slice_from(3).is_empty());
    test::panics([&] { (void)numbers.slice_from(4); });
}};
