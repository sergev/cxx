import core;
import text;
import test;

using core::Str, core::none;

static test::Case finding{"find", [] {
    test::equal(text::find("banana", "an"), 1u);
    test::equal(text::find_last("banana", "an"), 3u);
    test::equal(text::find("banana", "nab"), none);
    test::equal(text::find("aaab", "aab"), 1u);
    test::equal(text::find("ab", "abc"), none);
    test::equal(text::find_last("ab", "abc"), none);
    test::equal(text::find("", ""), 0u);
    test::equal(text::find_last("abc", ""), 3u);
    test::check(text::contains("abc", "c") && !text::contains("abc", "d"));
    test::check(text::starts_with("abc", "ab") && !text::starts_with("abc", "b"));
    test::check(text::ends_with("abc", "bc") && !text::ends_with("c", "bc"));
}};

static test::Case stripping{"strip and trim", [] {
    test::equal(text::strip_prefix("v1.2", "v"), "1.2");
    test::equal(text::strip_prefix("1.2", "v"), none);
    test::equal(text::strip_suffix("a.cpp", ".cpp"), "a");
    test::equal(text::trim(" \t a b\r\n"), "a b");
    test::equal(text::trim_start("  a "), "a ");
    test::equal(text::trim_end("  a "), "  a");
    test::equal(text::trim(" \n "), "");
}};

// Joins the parts with "|", to compare them in one go.
static text::String join(text::Split parts) {
    text::String result;
    for (Str part : parts) {
        result.append(part);
        result.append("|");
    }
    return result;
}

static test::Case splitting{"split", [] {
    test::equal(join(text::split("a,,b", ",")), "a||b|");
    test::equal(join(text::split("", ",")), "|");
    test::equal(join(text::split(",", ",")), "||");
    test::equal(join(text::split("a::b::", "::")), "a|b||");
    test::equal(join(text::lines("a\n\nb\r\nc")), "a||b|c|");
    test::equal(join(text::lines("a\n")), "a|");
    test::equal(join(text::lines("\n")), "|");
    test::equal(join(text::lines("")), "");
    auto halves = *text::split_once("key=a=b", "=");
    test::equal(halves.before, "key");
    test::equal(halves.after, "a=b");
    test::check(!text::split_once("key", "="));
    test::panics([] { (void)text::split("a", ""); }, "the separator is empty");
}};
