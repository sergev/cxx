import collections;
import core;
import test;
import text;

using collections::Map, collections::Set, collections::Vec;
using core::Str, core::i32, core::u32, core::usize;
using text::String;

namespace {

// A key whose hashes are nearly always the same.
struct Clumsy {
    int value;
    friend bool operator==(const Clumsy&, const Clumsy&) = default;
};
void hash_to(core::Hasher& hasher, const Clumsy& c) { hasher.add(c.value % 2); }

// A Map may contain the type that it is a member of.
struct Table {
    Map<String, Table> tables;
};

}  // namespace

static test::Case basics{"Map: insert, find and remove", [] {
    Map<String, int> map;
    test::check(map.is_empty() && !map.find("x") && !map.take("x"));
    test::check(map.insert(String("one"), 1));
    test::check(map.insert(String("two"), 0) && !map.insert(String("two"), 2));
    test::equal(map.replace(String("one"), 11), 1);
    test::check(!map.replace(String("zero"), 0) && map.remove("zero") && !map.remove("zero"));
    test::equal(map.size(), 2u);
    test::equal(map.find("one"), 11);
    test::equal(map.find(Str("two")), 2);
    test::equal(map["two"], 2);
    map["two"]++;
    test::equal(map.find_or_insert(String("two")), 3);
    map.find_or_insert(String("three")) = 5;
    test::equal(map.find_or_insert(String("four"), [] { return 4; }), 4);
    test::equal(*map.find_key("four"), "four");
    test::check(map.contains("three") && !map.contains("five"));
    test::panics([&] { map["five"]++; }, "the key is not in the Map");
    test::equal(map.take("one"), 11);
    test::check(!map.find("one"));
    test::equal(map.size(), 3u);

    const auto& fixed = map;
    test::equal(fixed["two"], 3);
    Map<usize, int> numbers{{5, 50}};
    test::equal(numbers.find(5), 50);
}};

static test::Case order{"Map: the order of the entries", [] {
    Map<i32, i32> map;
    for (i32 i = 0; i < 1000; i++)
        map.insert(i * 7919 % 1000, i);
    for (i32 i = 0; i < 1000; i += 3)
        test::equal(map.take(i * 7919 % 1000), i);
    map.insert(1 * 7919 % 1000, -1);  // keeps its place
    map.insert(0, 1000);              // is new again
    i32 i = 1;
    usize count = 0;
    for (auto [key, value] : map) {
        test::equal(key, i * 7919 % 1000);
        test::equal(value, i == 1 ? -1 : i);
        i += i % 3 == 2 ? 2 : 1;
        count++;
        value = 0;
    }
    test::equal(count, map.size());
    for (i32 value : map.values())
        test::equal(value, 0);
    Map<Str, i32> words{{"b", 1}, {"a", 2}, {"c", 3}};
    String keys;
    for (Str key : words.keys())
        keys.append(key);
    test::equal(keys, "bac");
}};

static test::Case compare{"Map: compared to a simple list", [] {
    Map<Clumsy, String> map;
    Map<u32, u32> simple;
    Vec<int> keys;
    u32 random = 1;
    for (int i = 0; i < 4000; i++) {
        random = random * 1103515245 + 12345;
        int key = static_cast<int>((random >> 16) % 60);
        usize place = 0;
        while (place < keys.size() && keys[place] != key)
            place++;
        bool present = place < keys.size();
        if ((random >> 8) % 2) {
            test::equal(map.insert(Clumsy{key}, String("x")), !present);
            simple.insert(u32(key), 1);
            if (!present)
                keys.push(key);
        } else {
            test::equal(map.remove(Clumsy{key}), present);
            test::equal(simple.remove(u32(key)), present);
            if (present)
                keys.take(place);
        }
        bool same = map.size() == keys.size() && simple.size() == keys.size();
        usize n = 0;
        for (auto [k, v] : map)
            same = same && k.value == keys[n++];
        for (int k : keys)
            same = same && map.contains(Clumsy{k}) && simple.contains(u32(k));
        if (!same)
            return test::fail("the contents differ");
    }
}};

static test::Case whole{"Map: clone, ==, retain and clear", [] {
    Map<Str, int> a{{"x", 1}, {"y", 2}, {"z", 3}}, b{{"z", 3}, {"x", 1}, {"y", 2}};
    test::check(a == b);
    b["x"] = 5;
    test::check(!(a == b));
    Map<Str, int> c = a.clone();
    c.retain([](Str, int value) { return value != 2; });
    test::equal(c.size(), 2u);
    test::check(!c.contains("y") && c.contains("z"));
    c.clear();
    test::check(c.is_empty() && !c.contains("x"));
    c.insert("x", 1);
    test::equal(c.size(), 1u);
    c = core::move(a);
    test::check(a.is_empty() && !a.contains("x") && c.size() == 3);
    a.insert("new", 1);
    test::equal(a["new"], 1);
    Table table;
    table.tables.insert(String("inner"), Table());
    test::check(table.tables["inner"].tables.is_empty());
}};

static test::Case sets{"Set", [] {
    Set<String> set;
    test::check(set.insert(String("b")) && set.insert(String("a")) && !set.insert(String("b")));
    test::check(set.contains("a") && !set.contains("c"));
    test::equal(*set.find("a"), "a");
    String all;
    for (Str s : set)
        all.append(s);
    test::equal(all, "ba");
    test::check(set.remove("b") && !set.remove("b"));
    test::equal(set.size(), 1u);

    Set<int> small{1, 2}, large{3, 2, 1, 2};
    test::equal(large.size(), 3u);
    test::check(large.contains_all(small) && !small.contains_all(large));
    large.retain([](int value) { return value < 3; });
    test::check(large == small && small.clone() == small);
}};
