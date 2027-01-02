import core;
import collections;
import fmt;
import regex;
import test;
import text;
import thread;

using namespace core;
using collections::Vec;
using regex::Captures, regex::Match, regex::Options, regex::Regex;
using text::String;

// The first match as "start-end", followed by the groups; or "no"; or the error. All ways of searching
// must find the same: with states, with so little memory that they are forgotten, and without.
static String found(Str pattern, Str text, Options options = {}) {
    String first;
    for (usize memory : {options.memory_limit, usize(5000), usize(0)}) {
        options.memory_limit = memory;
        String result;
        auto regex = Regex::compile(pattern, options);
        if (!regex)
            return fmt::format("{}: {}", regex.error().position, regex.error());
        auto captures = regex->captures(text);
        test::equal(regex->is_match(text), bool(captures));
        if (!captures)
            result = String("no");
        else
            for (usize i = 0; i < captures->size(); i++) {
                if (i > 0)
                    result.push(' ');
                if (auto group = (*captures)[i])
                    fmt::append(result, "{}-{}", group->position, group->end());
                else
                    result.push('-');
            }
        if (first.is_empty())
            first = core::move(result);
        else
            test::equal(result, first);
    }
    return first;
}

static String all(Str pattern, Str text, Options options = {}) {
    String result;
    const Regex regex = *Regex::compile(pattern, options);
    for (const Match& match : regex.find_all(text))
        fmt::append(result, "[{}]", match.text);
    return result;
}

static String repeat(Str text, usize count) { return text::repeat(text, count); }

static test::Case characters{"characters and sets", [] {
    test::equal(found("b", "abc"), "1-2");
    test::equal(found("x", "abc"), "no");
    test::equal(found("", "abc"), "0-0");
    test::equal(found("a.c", "a\nc abc"), "4-7");
    test::equal(found("ß.", "aßé"), "1-5");
    test::equal(found("^.$", "\U0001f600"), "0-4");
    test::equal(found("a\\.b", "axb a.b"), "4-7");
    test::equal(found("[a-c]+", "xxabcd"), "2-5");
    test::equal(found("[^a-c]+", "abxyc"), "2-4");
    test::equal(found("[]x]+", "a]x"), "1-3");
    test::equal(found("[^]x]+", "]ax"), "1-2");
    test::equal(found("[a-]+", "x-a"), "1-3");
    test::equal(found("[-a]+", "x-a"), "1-3");
    test::equal(found("[à-ÿ]+", "aéüz"), "1-5");
    test::equal(found("[^à-ÿ]", "é€"), "2-5");
    test::equal(found("[\\d.]+", "v1.25"), "1-5");
    test::equal(found("[\\D]+", "12ab3"), "2-4");
    test::equal(found("\\d+\\s\\w+", "a 12 b_1"), "2-8");
    test::equal(found("\\S\\W\\D", "a b"), "0-3");
    test::equal(found("[[:alpha:]]+[[:^alpha:]]", "1ab2"), "1-4");
    test::equal(found("[[:punct:][:xdigit:]]+", "xyz-fF9"), "3-7");
    test::equal(found("\\x41\\x{e9}\\u20ac\\u{1f600}\\n\\t\\r\\f\\v", "A\u00e9\u20ac\U0001f600\n\t\r\f\v"),
                "0-15");
    test::equal(found("[\\x00-\\x{10ffff}]", "\u20ac"), "0-3");
    // Bytes that are not UTF-8 match nothing.
    test::equal(found("[^a]", "\xff\xc3"), "no");
    test::equal(found("b", "\xff\x80" "b"), "2-3");
}};

static test::Case repeats{"repeats", [] {
    test::equal(found("ab*", "xabbb"), "1-5");
    test::equal(found("ab*?", "xabbb"), "1-2");
    test::equal(found("ab+c", "acabbc"), "2-6");
    test::equal(found("ab+?", "abb"), "0-2");
    test::equal(found("ab?c", "abbcac"), "4-6");
    test::equal(found("ab??", "ab"), "0-1");
    test::equal(found("a{2}", "aaa"), "0-2");
    test::equal(found("a{2,}", "baaaa"), "1-5");
    test::equal(found("a{2,3}", "aaaa"), "0-3");
    test::equal(found("a{2,3}?", "aaaa"), "0-2");
    test::equal(found("xa{0}y", "xy"), "0-2");
    test::equal(found("(?:ab){3}", "abababab"), "0-6");
    // Not a number of times
    test::equal(found("a{,2}", "a{,2}"), "0-5");
    test::equal(found("{a}{", "{a}{"), "0-4");
    test::equal(found("(a|bc)*d", "xabcad"), "1-6 4-5");
    test::equal(found("(a*)*", "aaa"), "0-3 0-3");
    test::equal(found("(a*)+", "b"), "0-0 0-0");
    test::equal(found("(?:a*?)*?b", "aab"), "0-3");
    test::equal(found("(|a)+", "aaa"), "0-0 0-0");
}};

static test::Case preferences{"what is preferred", [] {
    test::equal(found("a|ab", "ab"), "0-1");
    test::equal(found("ab|a", "ab"), "0-2");
    test::equal(found("b|abc", "abc"), "0-3");  // the one that begins first
    test::equal(found("(?:a|ab)(?:c|bcd)", "abcd"), "0-4");
    test::equal(found("|a", "a"), "0-0");
    test::equal(found("a||b", "b"), "0-0");
    test::equal(found("(a+)(a+)", "aaaa"), "0-4 0-3 3-4");
    test::equal(found("(a+?)(a+)", "aaaa"), "0-4 0-1 1-4");
}};

static test::Case conditions{"conditions", [] {
    test::equal(found("^b", "abc\nb"), "no");
    test::equal(found("^b", "abc\nb", {.multi_line = true}), "4-5");
    test::equal(found("c$", "abc\n"), "no");  // only at the very end
    test::equal(found("c$", "abc\n", {.multi_line = true}), "2-3");
    test::equal(found("(?m)^$", "a\n\nb"), "2-2");
    test::equal(found("(?m)\\Ab|b\\z", "a\nb\nb"), "4-5");
    test::equal(found("^^a$$", "a"), "0-1");
    test::equal(found("\\bis\\b", "this is"), "5-7");
    test::equal(found("\\Bis", "is this"), "5-7");
    test::equal(found("\\b", " \u00e9a"), "3-3");  // only ASCII counts as a word
    test::equal(found("\\B", "\u00e9"), "0-0");
    test::equal(found("a\\B", "a\u00e9"), "no");
    test::equal(found("(?:^|,)(\\w*)", ",b"), "0-0 0-0");
    test::equal(found("(\\b|x)*y", "xy"), "0-2 0-1");
    // Conditions see what is before the place where the search begins.
    const Regex word = *Regex::compile("\\bb");
    test::check(!word.find("ab", 1) && bool(word.find("a b", 2)));
    test::check(!Regex::compile("^b")->find("ab", 1) && bool(Regex::compile("(?m)^b")->find("\nb", 1)));
}};

static test::Case groups{"groups", [] {
    test::equal(found("(a)(b)?(?:c)(d)", "acd"), "0-3 0-1 - 2-3");
    test::equal(found("((a)|(b))+", "ab"), "0-2 1-2 0-1 1-2");
    test::equal(found("()", "x"), "0-0 0-0");
    const Regex date = *Regex::compile("(?<year>\\d+)-(?P<month>\\d+)(x)?");
    test::equal(date.group_count(), 4u);
    test::equal(date.group_name(1), "year");
    test::equal(date.group_name(0), "");
    auto captures = *date.captures("on 2026-12");
    test::equal(captures.size(), 4u);
    test::equal(captures[0]->text, "2026-12");
    test::equal(captures["year"]->text, "2026");
    test::equal(captures["month"]->position, 8u);
    test::check(!captures[3]);
    test::panics([&] { (void)captures[4]; }, "no such group");
    test::panics([&] { (void)captures["day"]; }, "no group with this name");
    test::panics([&] { (void)captures[""]; }, "no group with this name");
    test::panics([&] { (void)date.group_name(4); }, "no such group");
    test::equal(date.clone().pattern(), "(?<year>\\d+)-(?P<month>\\d+)(x)?");
}};

static test::Case options{"options", [] {
    test::equal(found("aB[c-d]\u00e9", "xAbD\u00e9", {.ignore_case = true}), "1-6");
    test::equal(found("\u00e9", "\u00c9", {.ignore_case = true}), "no");
    test::equal(found("[^a]", "Ab", {.ignore_case = true}), "1-2");
    test::equal(found("[Z-b]+", "aBz[", {.ignore_case = true}), "0-4");
    test::equal(found("a(?i)b|c", "aBC"), "0-2");
    test::equal(found("x(?:a(?i)b)c", "xaBC xaBc"), "5-9");
    test::equal(found("(?i:a)b", "AB Ab"), "3-5");
    test::equal(found("(?i)a(?-i)b", "AB Ab"), "3-5");
    test::equal(found("a.b", "a\nb", {.dot_matches_newline = true}), "0-3");
    test::equal(found("(?s).(?-s:.)", "\n\na"), "1-3");
    test::equal(found("(?im-s)^B.", "a\nbc"), "2-4");
}};

static test::Case literals{"ordinary text and beginnings", [] {
    test::equal(found("needle", repeat("need le needl", 20)), "no");
    test::equal(found("needle", text::concat(repeat("needl ", 50), "needle")), "300-306");
    test::equal(found("needle\\d+", text::concat(repeat("needle ", 50), "needle42")), "350-358");
    test::equal(found("\\bab+", text::concat(repeat("xab ", 50), "abb")), "200-203");
    test::equal(found("(?m)^ab", text::concat(repeat("xab\n", 50), "ab")), "200-202");
    test::equal(found("(?:ab)+c", "ababxababc"), "5-10");
    test::equal(regex::escape("a.b*[c]-{1}^$|\\(\u00e9)"), "a\\.b\\*\\[c\\]\\-\\{1\\}\\^\\$\\|\\\\\\(\u00e9\\)");
    String ascii;
    for (char c = 1; c < 127; c++)
        ascii.push(c);
    test::equal(found(regex::escape(ascii), ascii), "0-126");
}};

static test::Case many{"all matches", [] {
    test::equal(all("\\d+", "1 22 333"), "[1][22][333]");
    test::equal(all("a*", "baac"), "[][aa][]");
    test::equal(all("", "a\u00e9"), "[][][]");
    test::equal(all("x*", "\u20ac"), "[][]");
    test::equal(all("^a", "aaa"), "[a]");
    test::equal(all("(?m)^", "a\nb\n"), "[][][]");
    test::equal(all("a|\\b", "ab a"), "[a][][a]");
    test::equal(all("x", ""), "");
    const Regex comma = *Regex::compile("\\s*,\\s*");
    test::equal(fmt::format("{}", comma.split("a , b,,c")), "[a, b, , c]");
    test::equal(fmt::format("{}", comma.split("")), "[]");
    test::equal(comma.split("").size(), 1u);
    test::equal(comma.split(",").size(), 2u);
    test::panics([&] { (void)comma.find("a", 2); }, "after the end");
    test::panics([&] { (void)comma.captures("a", 2); }, "after the end");
    test::check(!comma.find("a", 1));
}};

static test::Case replacing{"replacing", [] {
    const Regex pair = *Regex::compile("(\\w+)=(?<value>\\w*)(!)?");
    test::equal(pair.replace_all("a=1, b=2!", "$2:$1"), "1:a, 2:b");
    test::equal(pair.replace_first("a=1, b=2", "${value}$$${1}0$3"), "1$a0, b=2");
    test::equal(pair.replace_all("a=1", "[$0]"), "[a=1]");
    test::equal(pair.replace_all("nothing", "x"), "nothing");
    test::equal(Regex::compile("")->replace_all("a\u00e9", "-"), "-a-\u00e9-");
    test::equal(pair.replace_all("a=1 b=22", [](const Captures& c) {
        return fmt::format("{}${}", c[1]->text, c["value"]->text.size());
    }), "a$1 b$2");
    for (Str wrong : std::initializer_list<Str>{"$", "$x", "${", "${}", "${x}", "$4", "${4}", "a$ b", "${+1}",
                                                "$99999999999999999999"})
        test::panics([&] { (void)pair.replace_all("", wrong); }, "must be followed by");
}};

static test::Case errors{"errors", [] {
    for (auto [pattern, message] : std::initializer_list<Str[2]>{
             {"a(b", "1: a ')' is missing"},
             {"a)b", "1: there is no '(' for this ')'"},
             {"a[b", "1: a ']' is missing"},
             {"a[]", "1: a ']' is missing"},
             {"[a-", "0: a ']' is missing"},
             {"*a", "0: there is nothing to repeat"},
             {"a|+", "2: there is nothing to repeat"},
             {"(?:{2})", "3: there is nothing to repeat"},
             {"a**", "2: there is nothing to repeat"},
             {"a+*", "2: there is nothing to repeat"},
             {"a{2}{3}", "4: there is nothing to repeat"},
             {"a+?+", "3: there is nothing to repeat"},
             {"a{3,2}", "1: the first number is larger than the second"},
             {"a{1001}", "1: the number is larger than 1000"},
             {"a{1,99999999999}", "1: the number is larger than 1000"},
             {"x[z-a]", "2: the range is the wrong way round"},
             {"[\\d-z]", "1: a range needs a character on both sides"},
             {"[a-\\d]", "1: a range needs a character on both sides"},
             {"[[:word]]", "1: there is no such class of characters"},
             {"a\\", "1: something must follow the '\\'"},
             {"\\q", "0: nothing is known by this name"},
             {"\\Z", "0: nothing is known by this name"},
             {"[\\b]", "1: nothing is known by this name"},
             {"(a)\\1", "3: references to groups are not possible, because their time could grow "
                        "without limit"},
             {"a(?=b)", "1: conditions for the text around a match are not possible"},
             {"(?<!b)", "0: conditions for the text around a match are not possible"},
             {"(?<1a>b)", "0: the name of the group is not valid"},
             {"(?<a", "0: the name of the group is not valid"},
             {"(?<a>b)(?<a>c)", "7: two groups have the same name"},
             {"(?x)", "0: the form of the group is not known"},
             {"(?", "0: the form of the group is not known"},
             {"(?i", "0: the form of the group is not known"},
             {"\\x4", "0: the number of the character is not valid"},
             {"\\x4\u00e9", "0: the number of the character is not valid"},
             {"\\x{110000}", "0: the number of the character is not valid"},
             {"\\x{d800}", "0: the number of the character is not valid"},
             {"\\x{+1}", "0: the number of the character is not valid"},
             {"\\x{41", "0: the number of the character is not valid"},
             {"\\u{}", "0: the number of the character is not valid"},
             {"a\xff", "1: the pattern is not UTF-8"},
             {"(?:a{1000}){1000}", "0: the pattern is too large"},
             {"((((((){1000}){1000}){1000}){1000}){1000}){1000}", "0: the pattern is too large"}})
        test::equal(found(pattern, ""), message);
    test::equal(found(repeat("(", 300), ""), "200: there are too many groups inside of each other");
    test::equal(found(repeat("(?:", 300), ""), "600: there are too many groups inside of each other");
    test::equal(found(text::concat(repeat("(", 200), "a", repeat(")", 200)), "a", {.size_limit = 100}),
                "0: the pattern is too large");
    test::equal(found("(?:a{20}){20}", repeat("a", 399)), "no");
    test::equal(found("(?:a{20}){20}", repeat("a", 401)), "0-400");
}};

// A matcher that tries one way after another would need years for these.
static test::Case linear{"time grows linearly", [] {
    const String line = repeat("a", 20000);
    for (usize memory : {usize(4) << 20, usize(0)}) {
        for (Str pattern : std::initializer_list<Str>{"(a*)*b", "(a|aa)+$", "(a|a)*b", "a*a*a*a*a*b", "(.*)(.*)(.*)x"}) {
            auto regex = *Regex::compile(pattern, {.memory_limit = memory});
            test::equal(regex.is_match(line), text::ends_with(pattern, "$"));
        }
    }
    // Here the states would need 2^21 rows.
    const String bits = repeat("abbabaaabbab", 2000);
    test::equal(Regex::compile("(?:a|b)*a(?:a|b){20}$")->is_match(bits), bits[bits.size() - 21] == 'a');
}};

static test::Case threads{"several threads use one pattern", [] {
    const Regex regex = *Regex::compile("(\\w+)@(\\w+)\\.com");
    const String text = repeat("me@example.org you@example.com ", 50);
    thread::parallel(8, [&](usize) {
        for (int i = 0; i < 50; i++) {
            usize count = 0;
            for (const Match& match : regex.find_all(text)) {
                count++;
                test::equal((*regex.captures(text, match.position))[1]->text, "you");
            }
            test::equal(count, 50u);
        }
    });
}};
