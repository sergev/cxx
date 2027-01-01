import algo;
import collections;
import core;
import test;
import text;

using collections::Map, collections::Set, collections::Vec;
using core::i32, core::Str, core::usize;
using text::String;

// Everything also works while compiling.
static_assert(algo::sum(algo::numbers(5)) == 10);
static_assert(algo::sum(algo::map(algo::numbers(1, 4), [](i32 x) { return x * x; })) == 14);

template <class R> static Vec<i32> list(R&& range) {
    return algo::collect<Vec<i32>>(range);
}

static test::Case adapt{"map, filter, take and skip", [] {
    i32 array[] = {1, 2, 3, 4, 5, 6};
    auto odd = [](i32 x) { return x % 2 == 1; };
    test::check(list(algo::filter(array, odd)) == Vec<i32>{1, 3, 5});
    test::check(list(algo::take(array, 2)) == Vec<i32>{1, 2});
    test::check(list(algo::take(array, 9)).size() == 6);
    test::check(list(algo::take(array, 0)).is_empty());
    test::check(list(algo::skip(array, 4)) == Vec<i32>{5, 6});
    test::check(list(algo::skip(array, 9)).is_empty());
    test::check(list(algo::reversed(array)) == Vec<i32>{6, 5, 4, 3, 2, 1});
    test::check(list(algo::reversed(Vec<i32>{1, 2})) == Vec<i32>{2, 1});
    test::check(list(algo::numbers(3, 1)).is_empty());
    // a chain that owns all its parts
    auto chain = algo::take(algo::filter(algo::map(Vec<i32>{1, 2, 3, 4, 5},
                                                   [n = 10](i32 x) { return x + n; }), odd), 2);
    auto moved = core::move(chain);
    test::check(list(moved) == Vec<i32>{11, 13});
    // elements can be changed through a range
    for (i32& x : algo::filter(array, odd))
        x = 0;
    test::equal(algo::sum(array), 12);
}};

static test::Case side_by_side{"enumerate and zip", [] {
    Str names[] = {"a", "b", "c"};
    String all;
    for (auto [i, name] : algo::enumerate(names))
        for (usize k = 0; k <= i; k++)
            all.append(name);
    test::equal(all, "abbccc");
    Vec<i32> numbers{5, 6};
    for (auto [number, name] : algo::zip(numbers, names))
        number += name == "a" ? 10 : 20;
    test::check(numbers == Vec<i32>{15, 26});
    Map<Str, i32> ages{{"x", 1}, {"y", 2}};
    i32 sum = 0;
    for (auto [i, entry] : algo::enumerate(ages))
        sum += i32(i) * 10 + entry.value;
    test::equal(sum, 13);
}};

static test::Case folds{"searching and counting", [] {
    Vec<i32> v{3, 1, 4, 1, 5};
    test::equal(algo::fold(v, String("n"), [](String s, i32 x) {
        s.push(static_cast<char>('0' + x));
        return s;
    }), "n31415");
    test::equal(algo::count(v), 5u);
    test::equal(algo::count_if(v, [](i32 x) { return x == 1; }), 2u);
    test::check(algo::contains(v, 4) && !algo::contains(v, 9));
    test::check(algo::any(v, [](i32 x) { return x > 4; }));
    test::check(!algo::all(v, [](i32 x) { return x > 1; }));
    test::equal(algo::position_of(v, 1), 1u);
    test::check(!algo::position_of(v, 7));
    *algo::find_if(v, [](i32 x) { return x == 4; }) = 40;
    test::equal(v[2], 40);
    test::equal(algo::smallest(v), 1);
    test::equal(algo::largest(v), 40);
    test::check(!algo::smallest(Vec<i32>()));
    auto texts = Vec<String>::of(String("bb"), String("a"));
    test::equal(*algo::smallest(texts), "a");
    test::equal(algo::collect<Set<i32>>(v).size(), 4u);
    test::equal(algo::collect<collections::Deque<i32>>(v).size(), v.size());
}};

static test::Case comparing{"equal and compare", [] {
    Vec<i32> a{1, 2}, b{1, 2, 3}, c{1, 3};
    test::check(algo::equal(a, algo::numbers(1, 3)) && !algo::equal(a, b) && !algo::equal(b, a));
    test::check(algo::compare(a, b) < 0 && algo::compare(c, b) > 0 && algo::compare(a, a) == 0);
}};
