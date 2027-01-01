import core;
import test;

using core::Str;
using core::usize;

static_assert(Str("abc").size() == 3 && Str().is_empty() && Str("").is_empty());
static_assert(Str("abc") == "abc" && Str("abc") != "abd" && Str("ab") != "abc");
static_assert(Str("ab") < "abc" && Str("b") > "abc" && Str("") < "a");
static_assert(Str("hello").slice(1, 3) == "el" && Str("hello").slice_from(5) == "");
static_assert(Str("a\0b").size() == 3);

test::Case bytes{"bytes of a Str", [] {
    Str text = "h\u00e9";
    test::equal(text.size(), 3u);
    test::equal(text[0], 'h');
    test::equal(core::bytes_of(text)[1], 0xc3);
    test::check(Str("\xff") > "a");  // bytes are not negative
    int count = 0;
    for (char c : text)
        count += c != 0;
    test::equal(count, 3);
}};

test::Case from_c{"text from C", [] {
    const char* text = "abc";
    test::equal(Str::from_c(text), "abc");
}};

test::Case ranges{"Str out of range", [] {
    Str text = "abc";
    test::check(test::panics([&] { (void)text[3]; }, "index 3 is out of range for size 3"));
    test::check(test::panics([&] { (void)text.slice(0, 4); }, "index 4"));
    test::check(test::panics([&] { (void)text.slice(3, 2); }, "index 3"));
    test::check(test::panics([&] { (void)text.slice_from(4); }, "index 4"));
    char full[2] = {'a', 'b'};
    test::check(test::panics([&] { (void)Str(full); }, "not a string literal"));
}};
