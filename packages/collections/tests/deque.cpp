import collections;
import core;
import test;
import text;

using collections::Deque, collections::Vec;
using core::usize;
using text::String;

static test::Case ends{"Deque: both ends", [] {
    Deque<int> d;
    test::check(d.is_empty() && !d.pop_back() && !d.pop_front() && !d.first() && !d.last());
    d.push_back(2);
    d.push_back(3);
    d.push_front(1);
    test::check(d == Deque<int>{1, 2, 3});
    test::equal(*d.first(), 1);
    test::equal(*d.last(), 3);
    test::equal(d[1], 2);
    test::panics([&] { d[3]++; }, "index 3");
    test::equal(*d.pop_front(), 1);
    test::equal(*d.pop_back(), 3);
    test::equal(*d.pop_back(), 2);
    test::check(d.is_empty());
}};

// Every sequence of changes must give the same as with a Vec.
static test::Case compare{"Deque: compared to Vec", [] {
    Deque<String> d;
    Vec<String> v;
    core::u32 random = 1;
    for (int i = 0; i < 5000; i++) {
        random = random * 1103515245 + 12345;
        String text;
        text.push(static_cast<char>('a' + (random >> 8) % 26));
        // longer and shorter in turn
        switch ((random >> 16) % (i / 500 % 2 == 0 ? 3 : 5)) {
        case 0:
            d.push_front(text.clone());
            v.insert(0, core::move(text));
            break;
        case 1: case 2:
            d.push_back(text.clone());
            v.push(core::move(text));
            break;
        case 3: test::check(d.pop_back() == v.pop()); break;
        case 4:
            if (auto front = d.pop_front())
                test::equal(*front, v.remove(0));
            break;
        }
        if (d.size() != v.size())
            return test::fail("the sizes differ");
    }
    usize i = 0;
    for (const String& s : d)
        test::equal(s, v[i++]);
    test::equal(i, v.size());
    Deque<String> copy = d.clone();
    test::check(copy == d);
    Deque<String> moved = core::move(d);
    test::check(d.is_empty() && moved == copy);
    moved.clear();
    test::check(moved.is_empty() && !(moved == copy));
}};
