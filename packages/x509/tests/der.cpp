import core;
import test;
import x509;

using core::u8, core::usize;
using x509::DerReader;

template <usize n>
static bool can_take(const u8 (&data)[n]) {
    return bool(DerReader(data).take());
}

static test::Case values{"DER", [] {
    const u8 data[] = {4, 2, 7, 8, 5, 0};
    DerReader reader(data);
    test::check(reader.has(4));
    test::check(!reader.take(5));
    auto content = reader.take(4);
    test::check(content && content->size() == 2 && (*content)[1] == 8);
    auto last = reader.take();
    test::check(last && last->tag == 5 && last->content.is_empty() && last->whole.size() == 2);
    test::check(reader.is_empty());
    test::check(!reader.take());

    test::check(!can_take({4}));
    test::check(!can_take({4, 1}));
    test::check(!can_take({4, 0x80, 0, 0}));               // no size
    test::check(!can_take({4, 0x81, 1, 0}));               // not the shortest form
    test::check(!can_take({4, 0x82, 0, 1, 0}));
    test::check(!can_take({4, 0x85, 1, 0, 0, 0, 0, 0}));   // too large
    test::check(!can_take({4, 0x84, 0xff, 0xff, 0xff, 0xff, 0}));
    test::check(!can_take({0x1f, 0, 0}));
    u8 large[3 + 128] = {4, 0x81, 128};
    test::check(can_take(large));
}};

static test::Case numbers{"DER numbers", [] {
    auto number = [](auto&&... bytes) {
        const u8 data[] = {2, sizeof...(bytes), static_cast<u8>(bytes)...};
        return DerReader(data).take_small_number();
    };
    test::equal(*number(0), 0);
    test::equal(*number(127), 127);
    test::equal(*number(0, 128), 128);
    test::equal(*number(0x7f, 0xff, 0xff, 0xff), 0x7fffffff);
    test::check(!number(0x80));
    test::check(!number(0, 1));
    test::check(!number(1, 0, 0, 0, 0));
    const u8 none[] = {2, 0};
    test::check(!DerReader(none).take_small_number());
}};
