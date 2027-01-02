import core;
import text;
import test;

using core::Str, core::none, core::usize;

static test::Case finding{"find", [] {
    test::equal(text::position_of("banana", "an"), 1u);
    test::equal(text::last_position_of("banana", "an"), 3u);
    test::equal(text::position_of("banana", "nab"), none);
    test::equal(text::position_of("aaab", "aab"), 1u);
    test::equal(text::position_of("ab", "abc"), none);
    test::equal(text::last_position_of("ab", "abc"), none);
    test::equal(text::position_of("", ""), 0u);
    test::equal(text::last_position_of("abc", ""), 3u);
    test::check(text::contains("abc", "c") && !text::contains("abc", "d"));
    test::check(text::starts_with("abc", "ab") && !text::starts_with("abc", "b"));
    test::check(text::ends_with("abc", "bc") && !text::ends_with("c", "bc"));
}};

// 16 and 64 places are compared at once, so try everything around these sizes.
static test::Case long_texts{"find in long texts", [] {
    for (usize size = 1; size < 150; size++) {
        text::String text = text::repeat("a", size);
        test::equal(text::position_of(text, "b"), none);
        test::equal(text::position_of(text, "ab"), none);
        for (usize at = 0; at < size; at++) {
            const text::String other =
                text::concat(text.slice(0, at), "b", text.slice(at + 1, size));
            test::equal(text::position_of(other, "b"), at);
            test::equal(text::position_of(other, "ab"), at == 0 ? none : core::Option(at - 1));
            test::equal(text::position_of(other, "ba"), at + 1 == size ? none : core::Option(at));
            test::equal(text::position_of(other, "aaaaaaaaaaaaaaaaaaaab"),
                        at < 20 ? none : core::Option(at - 20));
        }
    }
    for (usize at = 0; at < 40; at++) {
        core::u8 bytes[40];
        __builtin_memset(bytes, 'a', sizeof bytes);
        test::equal(text::position_of_invalid(bytes), none);
        bytes[at] = 0x80;
        test::equal(text::position_of_invalid(bytes), at);
    }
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
