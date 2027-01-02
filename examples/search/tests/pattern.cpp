import core;
import fmt;
import search;
import test;
import text;

using core::Str;
using search::Pattern;

// What the pattern finds, as "start-end", or "no", or the reason why it is wrong.
static text::String found(Str source, Str line, Pattern::Options options = {}) {
    auto pattern = Pattern::compile(source, options);
    if (!pattern)
        return fmt::format("{}: {}", pattern.error().position, pattern.error());
    auto match = pattern->find(line);
    return match ? fmt::format("{}-{}", match->start, match->end) : text::String("no");
}

static test::Case basics{"basics", [] {
    test::equal(found("b", "abc"), "1-2");
    test::equal(found("x", "abc"), "no");
    test::equal(found("", "abc"), "0-0");
    test::equal(found("^b", "abc"), "no");
    test::equal(found("^a.c$", "abc"), "0-3");
    test::equal(found("ß.", "aßé"), "1-5");
    test::equal(found("a\\.b", "a.b axb"), "0-3");
}};

static test::Case repeats{"repeats", [] {
    test::equal(found("ab*", "xabbb"), "1-5");
    test::equal(found("ab+c", "acabbc"), "2-6");
    test::equal(found("ab?c", "abbcac"), "4-6");
    test::equal(found("(ab)+", "xababa"), "1-5");
    test::equal(found("(a|bc)*d", "xabcad"), "1-6");
    test::equal(found("(a*)*", "aaa"), "0-3");
    test::equal(found("(a|b|c)x", "cx"), "0-2");
}};

static test::Case sets{"sets", [] {
    test::equal(found("[a-c]+", "xxabcd"), "2-5");
    test::equal(found("[^a-c]+", "abxyc"), "2-4");
    test::equal(found("[]x]+", "a]x"), "1-3");
    test::equal(found("[a-]+", "x-a"), "1-3");
    test::equal(found("\\d+\\s\\w+", "a 12 b_1"), "2-8");
    test::equal(found("[\\d.]+", "v1.25"), "1-5");
}};

static test::Case options{"options", [] {
    test::equal(found("aB[c-d]", "xAbD", {.ignore_case = true}), "1-4");
    test::equal(found("a.c", "abc a.c", {.is_literal = true}), "4-7");
    test::equal(found("is", "this is", {.whole_words = true}), "5-7");
    test::equal(found("\\bis", "this is"), "5-7");
}};

static test::Case errors{"errors", [] {
    test::equal(found("a(b", ""), "3: a ')' is missing");
    test::equal(found("a)b", ""), "1: there is no '(' for this ')'");
    test::equal(found("*a", ""), "0: there is nothing to repeat");
    test::equal(found("[a", ""), "2: a ']' is missing");
    test::equal(found("[z-a]", ""), "4: the range is the wrong way round");
    test::equal(found("a\\", ""), "2: something must follow the '\\'");
}};

// A matcher that tries one way after another would need years.
static test::Case linear{"time grows linearly", [] {
    text::String line;
    for (int i = 0; i < 5000; i++)
        line.push('a');
    test::equal(found("(a*)*b", line), "no");
    test::equal(found("(a|aa)+$", line), "0-5000");
}};
