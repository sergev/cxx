import core;
import text;
import test;

using core::Str, core::usize;
using text::String;

static test::Case growing{"String grows", [] {
    String s;
    test::check(s.is_empty());
    for (int i = 0; i < 1000; i++)
        s.append("ab");
    test::equal(s.size(), 2000u);
    test::equal(s.slice(1996, 2000), "abab");
    usize capacity = s.capacity();
    s.clear();
    test::equal(s, "");
    test::equal(s.capacity(), capacity);
    s.append("x");
    s.append(s);
    s.append(s);
    test::equal(s, "xxxx");
}};

static test::Case append_itself{"append a part of itself", [] {
    String s("0123456789abcdef");
    test::equal(s.capacity(), 16u);  // so the next append has to move the text
    s.append(s.slice(10, 16));
    test::equal(s, "0123456789abcdefabcdef");
    s.insert(1, s.slice(0, 3));
    test::equal(s, "0012123456789abcdefabcdef");
}};

static test::Case copies{"move, clone and compare", [] {
    String a("hello");
    String b = a.clone();
    b.append("!");
    test::equal(a, "hello");
    a = core::move(b);
    test::equal(a, "hello!");
    test::check(b.is_empty());
    String c = core::move(a);
    test::equal(c, "hello!");
    test::check(a.is_empty());
    String& same = c;
    c = core::move(same);
    test::equal(c, "hello!");
    test::check(String("a") < String("b") && String("a") < "b" && String("a") == String("a"));
    test::equal(text::concat("a", String("b"), Str("c")), "abc");
}};
static_assert(!core::Copyable<String>);

static test::Case characters{"characters in UTF-8", [] {
    String s;
    for (char32_t c : {U'a', U'\u00e9', U'\u20ac', U'\U0001f600'})
        s.push(c);
    s.push('z');
    test::equal(s, "a\u00e9\u20ac\U0001f600z");
    test::equal(s.size(), 11u);
    test::equal(text::count_characters(s), 5u);
    char32_t sum = 0;
    for (char32_t c : text::characters(s))
        sum += c;
    test::equal(sum, U'a' + 0xe9 + 0x20ac + 0x1f600 + U'z');
}};

static test::Case validation{"invalid UTF-8", [] {
    auto position = [](Str s) { return text::position_of_invalid(core::bytes_of(s)); };
    test::equal(position("a\u00e9\u20ac\U0001f600\U0010ffff"), core::none);
    test::equal(position("ab\x80"), 2u);
    test::equal(position("\xc3"), 0u);                  // cut off
    test::equal(position("a\xe2\x82"), 1u);
    test::equal(position("\xc0\x80"), 0u);              // longer than necessary
    test::equal(position("\xe0\x9f\xbf"), 0u);
    test::equal(position("\xf0\x8f\xbf\xbf"), 0u);
    test::equal(position("\xed\xa0\x80"), 0u);          // half of a UTF-16 pair
    test::equal(position("\xf4\x90\x80\x80"), 0u);      // beyond Unicode
    test::equal(position("\xff"), 0u);

    test::equal(*String::from_utf8(core::bytes_of("ok")), "ok");
    test::equal(String::from_utf8(core::bytes_of("o\xff")).error().position, 1u);
    test::equal(text::count_characters("\xff\xfe" "a"), 3u);
}};

static test::Case misuse{"panics of String", [] {
    static String s("\u00e9x");
    test::panics([] { s.truncate(1); }, "inside a character");
    test::panics([] { s.truncate(4); }, "index 4 is out of range for size 3");
    test::panics([] { s.insert(1, "a"); }, "inside a character");
    test::panics([] { (void)s[3]; }, "index 3");
    test::panics([] { s.push('\xe9'); }, "part of a character");
    test::panics([] { s.push(char32_t(0xd800)); }, "not a Unicode character");
    test::panics([] { (void)text::decode(""); }, "no character");
    test::panics([] { s.reserve(core::max_of<usize>); }, "out of memory");
    s.truncate(2);
    test::equal(s, "\u00e9");
}};

static test::Case joining{"join and from_utf8_lossy", [] {
    Str parts[] = {"a", "", "b"};
    test::equal(text::join(parts, ", "), "a, , b");
    test::equal(text::join(core::Span<const Str>(), ", "), "");
    test::equal(text::join(text::split("a b", " "), "-"), "a-b");
    test::equal(String::from_utf8_lossy(core::bytes_of("a\xff\xe2\x82" "b\u00e9")),
                "a\ufffd\ufffd\ufffd" "b\u00e9");
}};

static test::Case changed{"repeat, letters and digits", [] {
    test::equal(text::repeat("ab", 3), "ababab");
    test::equal(text::repeat("ab", 0), "");
    test::panics([] { (void)text::repeat("ab", core::max_of<core::usize>); }, "out of memory");
    test::equal(text::to_ascii_lower("aZ@[`{\u00c4A"), "az@[`{\u00c4a");
    test::equal(text::to_ascii_upper("aZ@[`{\u00e4z"), "AZ@[`{\u00e4Z");
    test::check(text::is_same_ignoring_ascii_case("Content-Type", "content-type"));
    test::check(!text::is_same_ignoring_ascii_case("a", "ab"));
    test::check(!text::is_same_ignoring_ascii_case("@", "`"));

    const core::u8 bytes[] = {0, 0x1f, 0xab, 0xff};
    test::equal(text::to_hex(bytes), "001fabff");
    core::u8 back[4] = {};
    test::check(bool(text::parse_hex("001FabFf", back)));
    test::equal(text::to_hex(back), "001fabff");
    test::check(bool(text::parse_hex("", {})));
    for (Str wrong : {Str(""), Str("001fabf"), Str("001fabff00"), Str("001fabfg"), Str("001fab+1")})
        test::check(!text::parse_hex(wrong, back));

    test::equal(*text::as_utf8(core::bytes_of("\u20ac")), "\u20ac");
    test::check(!text::as_utf8(bytes));
}};
