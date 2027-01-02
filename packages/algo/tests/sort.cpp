import algo;
import collections;
import core;
import test;
import text;

using collections::Vec;
using core::i32, core::Span, core::Str, core::u32, core::usize;
using text::String;

namespace {

struct Item {
    i32 key;
    i32 number;
};
constexpr bool by_key(const Item& a, const Item& b) { return a.key < b.key; }

// Too large to be moved for nothing.
struct Large {
    i32 key, number;
    i32 rest[6];
};

}  // namespace

static_assert([] {
    i32 a[] = {3, 1, 2};
    algo::sort(a);
    return a[0] == 1 && a[1] == 2 && a[2] == 3;
}());

static test::Case all_kinds{"sort and stable_sort", [] {
    u32 random = 1;
    for (usize size : {0, 1, 2, 3, 15, 16, 17, 20, 21, 50, 1000, 3000, 20000}) {
        for (int kind = 0; kind < 6; kind++) {
            Vec<Item> items;
            core::i64 sum = 0;
            for (usize i = 0; i < size; i++) {
                random = random * 1103515245 + 12345;
                i32 n = i32(i), r = i32(random >> 8);
                i32 keys[] = {r, r % 5, n, -n, 7, n % 64 == 0 ? r : n};
                items.push({keys[kind], n});
                sum += keys[kind];
            }
            Vec<Item> copy = items.clone();
            algo::sort(items, by_key);
            algo::stable_sort(copy, by_key);
            test::check(algo::is_sorted(items, by_key));
            test::check(algo::is_sorted(copy, [](const Item& a, const Item& b) {
                return a.key < b.key || (a.key == b.key && a.number < b.number);
            }));
            for (const Item& item : items)
                sum -= item.key;
            test::equal(sum, 0);

            Vec<Large> large;
            for (const Item& item : copy)
                large.push({item.number % 100, item.number, {item.key}});
            auto by_large_key = [](const Large& a, const Large& b) { return a.key < b.key; };
            algo::sort(large, by_large_key);
            test::check(algo::is_sorted(large, by_large_key));
        }
    }
}};

static test::Case equals{"sort is fast for equal elements", [] {
    for (i32 kinds : {1, 2, 3, 50}) {
        Vec<i32> values;
        for (i32 i = 0; i < 50000; i++)
            values.push(i * 7919 % 50021 % kinds);
        usize calls = 0;
        algo::sort(values, [&](i32 a, i32 b) {
            calls++;
            return a < b;
        });
        test::check(algo::is_sorted(values));
        test::check(calls < 50000 * 20);
    }
}};

// Input that makes the usual quicksort slow: it finds the worst order by answering comparisons
// only when it must. (M. D. McIlroy, "A Killer Adversary for Quicksort")
static test::Case adversary{"sort is fast for every input", [] {
    constexpr i32 size = 4000;
    auto value = Vec<i32>::filled(size, size);  // `size` means "not decided"
    i32 solid = 0, candidate = 0;
    usize calls = 0;
    auto order = algo::collect<Vec<i32>>(algo::numbers(size));
    algo::sort(order, [&](i32 a, i32 b) {
        calls++;
        if (value[usize(a)] == size && value[usize(b)] == size)
            value[usize(a == candidate ? a : b)] = solid++;
        if (value[usize(a)] == size)
            candidate = a;
        else if (value[usize(b)] == size)
            candidate = b;
        return value[usize(a)] < value[usize(b)];
    });
    test::check(calls < 400000);  // 4000 squared is 16,000,000
}};

static test::Case owners{"sorting elements that cannot be copied", [] {
    Vec<String> names;
    for (Str name : text::split("pear fig apple kiwi banana cherry fig", " "))
        names.emplace(name);
    algo::sort(names);
    test::equal(names[0], "apple");
    test::equal(names[6], "pear");
    names.truncate(algo::unique(names));
    test::equal(names.size(), 6u);
    algo::sort_by_key(names, [](const String& s) { return s.size(); });
    String all;
    for (Str name : names)
        all.append(name);
    test::equal(all, "figkiwipearapplebananacherry");
}};

static test::Case in_place{"reverse, rotate, fill and copy", [] {
    Vec<i32> v{1, 2, 3, 4, 5};
    algo::reverse(v);
    test::check(v == Vec<i32>{5, 4, 3, 2, 1});
    algo::rotate(v, 2);
    test::check(v == Vec<i32>{3, 2, 1, 5, 4});
    algo::rotate(v, 5);
    test::equal(v[0], 3);
    test::panics([&] { algo::rotate(v, 6); });
    algo::fill(v.slice(1, 3), 0);
    test::check(v == Vec<i32>{3, 0, 0, 5, 4});
    i32 target[5];
    algo::copy(v, target);
    test::equal(target[3], 5);
    test::panics([&] { algo::copy(v.slice(0, 2), target); }, "the sizes differ");
}};

static test::Case searching{"binary_search and bounds", [] {
    Vec<i32> v{1, 3, 3, 3, 7};
    test::equal(algo::lower_bound(v, 3), 1u);
    test::equal(algo::upper_bound(v, 3), 4u);
    test::equal(algo::lower_bound(v, 9), 5u);
    test::equal(algo::binary_search(v, 3), 1u);
    test::equal(algo::binary_search(v, 7), 4u);
    test::check(!algo::binary_search(v, 4) && !algo::binary_search(v, 8));
    test::check(!algo::binary_search(Vec<i32>(), 1));
}};
