import core;
import algo;
import fmt;
import test;
import text;
import time;
import toml;

using core::Str;
using text::String;

static String error(Str text) {
    auto r = toml::parse(text);
    return r ? String("no error") : fmt::format("{}: {}", r.error().line, r.error());
}

static test::Case values{"values", [] {
    auto r = toml::parse(R"(# comment
title = "a \"b\" \u00e9\n\U0001F600"   # comment
path = 'C:\dir'
count = -12
"quoted key" = true

[package]
name = "greet"
list = [ "x", 'y', # comment
         "z", ]
[dependencies]
text = { path = "../text", deep = { a = +1 } }
none = {}
)");
    if (!r)
        return test::fail(r.error().message());
    test::equal(r->find("title")->string, "a \"b\" \u00e9\n\U0001f600");
    test::equal(r->find("path")->string, "C:\\dir");
    test::equal(r->find("count")->integer, -12);
    test::check(r->find("quoted key")->boolean);
    auto& package = *r->find("package");
    test::equal(package.find("list")->items.size(), 3u);
    test::equal(package.members[0].line, 8);
    auto& text = *r->find("dependencies")->find("text");
    test::equal(text.find("path")->string, "../text");
    test::equal(text.find("deep")->find("a")->integer, 1);
    test::check(!r->find("missing"));
}};

static test::Case numbers{"numbers", [] {
    auto r = *toml::parse("a = [1_000, 0xdead_BEEF, 0o17, 0b101, -0, +7, 9223372036854775807]\n"
                          "b = [1.5, -2e3, 1_0.2_5E-1, 0.0, inf, -inf, +1.0]\nc = nan\n");
    const core::i64 integers[] = {1000, 0xdeadbeef, 15, 5, 0, 7, core::max_of<core::i64>};
    for (auto [i, item] : algo::enumerate(r.find("a")->items)) {
        test::check(item.kind == toml::Kind::integer);
        test::equal(item.integer, integers[i]);
    }
    const core::f64 floating[] = {1.5, -2000, 1.025, 0, __builtin_inf(), -__builtin_inf(), 1};
    for (auto [i, item] : algo::enumerate(r.find("b")->items)) {
        test::check(item.kind == toml::Kind::floating);
        test::equal(item.floating, floating[i]);
    }
    test::check(__builtin_isnan(r.find("c")->floating));
}};

static test::Case times{"dates and times", [] {
    auto r = *toml::parse("a = 2026-12-31T18:30:05.25+02:00\nb = 2026-12-31 18:30z # comment\n"
                          "c = 2026-12-31t18:30:05\nd = 2026-12-31 # comment\n"
                          "e = 18:30:05.1234567899\nf = 2026-12-31T18:30-00:30\n");
    auto& a = *r.find("a");
    test::check(a.kind == toml::Kind::date_time);
    test::equal(fmt::format("{}", time::DateTime(a.date, a.time, a.offset_minutes)),
                "2026-12-31T18:30:05.25+02:00");
    auto& b = *r.find("b");
    test::check(b.kind == toml::Kind::date_time && b.offset_minutes == 0);
    test::equal(b.time.minute(), 30);
    test::check(r.find("c")->kind == toml::Kind::local_date_time);
    test::equal(r.find("c")->time.second(), 5);
    test::check(r.find("d")->kind == toml::Kind::date);
    test::equal(r.find("d")->date.day(), 31);
    test::check(r.find("e")->kind == toml::Kind::time);
    test::equal(r.find("e")->time.nanosecond(), 123'456'789);  // not rounded
    test::equal(r.find("f")->offset_minutes, -30);
}};

static test::Case long_strings{"strings of several lines", [] {
    auto string = [](Str value) {
        auto r = toml::parse(text::concat("x = ", value, "\ny = 1"));
        return r && r->find("y") ? r->find("x")->string.clone() : String("error");
    };
    test::equal(string("\"\"\"\na\r\n\tb\\n\n\"\"\""), "a\n\tb\n\n");
    test::equal(string("'''\na\\n\n'''"), "a\\n\n");
    test::equal(string("\"\"\"a \\  \n\n  \t b\"\"\""), "a b");
    test::equal(string("\"\"\"\"\"\""), "");
    test::equal(string("\"\"\"a\"b\"\"c\"\"\""), "a\"b\"\"c");
    test::equal(string("\"\"\"a\"\"\"\"\""), "a\"\"");
    test::equal(string("''''a''''"), "'a'");
    test::equal(string("\"\\x41\\e\""), "A\x1b");
    test::equal(toml::parse("a = '''\n\n'''\nb = 1\n")->find("b")->line, 4);
}};

static test::Case dotted{"names with dots", [] {
    auto r = *toml::parse("\ufeffa.b = 1\na . \"c.d\" = 2\n[a.e]\nx = 1\n"
                          "[t]\nu.v.w = {p.q = 3, p.r = 4,\n # comment\n}\n[t.u.z]\n");
    test::equal(r.members.size(), 2u);
    test::equal(r.find("a")->members.size(), 3u);
    test::equal(r.find("a")->find("c.d")->integer, 2);
    test::equal(r.find("a")->find("c.d")->line, 2);
    auto& u = *r.find("t")->find("u");
    test::equal(u.find("v")->find("w")->find("p")->find("r")->integer, 4);
    test::check(bool(u.find("z")));
}};

static test::Case headers{"headers", [] {
    auto r = *toml::parse("[a.b]\nx = 1\n[a]\ny = 2\n[[v]]\nn = 1\n[v.sub]\nz = 1\n[[v]]\nn = 2\r\n");
    test::equal(r.find("a")->find("b")->find("x")->integer, 1);
    test::equal(r.find("a")->find("y")->integer, 2);
    test::equal(r.find("v")->items.size(), 2u);
    test::check(bool(r.find("v")->items[0].find("sub")));
    test::equal(r.find("v")->items[1].find("n")->integer, 2);
    test::equal(error("[a]\n[a.b]\n[a.c]\n"), "no error");
}};

static test::Case errors{"errors", [] {
    for (auto [text, expected] : std::initializer_list<Str[2]>{
             {"a = 1\na = 2\n", "2: 'a' is already defined"},
             {"[a]\n[a]\n", "2: 'a' is already defined"},
             {"[a]\n[[a]]\n", "2: 'a' is already defined"},
             {"[[a]]\n[a]\n", "2: 'a' is already defined"},
             {"a = {}\n[a.b]\n", "2: 'a' is already defined"},
             {"a = [1]\n[[a]]\n", "2: 'a' is already defined"},
             {"a = {b = 1, b = 2}", "1: 'b' is already defined"},
             {"\na\n", "2: expected '=' after 'a'"},
             {"a.b = 1\na.b = 2", "2: 'b' is already defined"},
             {"a = 1\na.b = 2", "2: 'a' is already defined"},
             {"a = {}\na.b = 2", "2: 'a' is already defined"},
             {"a.b = 1\n[a]\n", "2: 'a' is already defined"},
             {"a.b = 1\n[[a]]\n", "2: 'a' is already defined"},
             {"[a.b.c]\n[a]\nb.d = 1", "3: 'b' is already defined"},
             {"[[a.b]]\n[a]\nb.c = 1", "3: 'b' is already defined"},
             {"a. = 1", "1: expected a name"},
             {"\"\"\"a\"\"\" = 1", "1: expected '=' after ''"},
             {"a =", "1: expected a value"},
             {"a = 1 2", "1: expected the end of the line"},
             {"a = \"b", "1: the string has no closing quote"},
             {"a = \"b\nc\"", "1: the string has no closing quote"},
             {"a = \"\\", "1: unknown escape in the string"},
             {"a = \"\\u12\"", "1: wrong character code in the string"},
             {"a = \"\\ud800\"", "1: wrong character code in the string"},
             {"a = \"\x01\"", "1: control character in the string"},
             {"a = 012", "1: '012' is not a value"},
             {"a = -", "1: '-' is not a value"},
             {"a = demo", "1: 'demo' is not a value; texts need quotes"},
             {"a = 99999999999999999999", "1: the number '99999999999999999999' is too large"},
             {"a = 0x8000000000000000", "1: the number '0x8000000000000000' is too large"},
             {"a = 1e400", "1: the number '1e400' is too large"},
             {"a = 1.", "1: '1.' is not a value"},
             {"a = .5", "1: '.5' is not a value"},
             {"a = 1e", "1: '1e' is not a value"},
             {"a = 1__0", "1: '1__0' is not a value"},
             {"a = 1_", "1: '1_' is not a value"},
             {"a = 1_.5", "1: '1_.5' is not a value"},
             {"a = -0x1", "1: '-0x1' is not a value"},
             {"a = 0x+1", "1: '0x+1' is not a value"},
             {"a = 0x_1", "1: '0x_1' is not a value"},
             {"a = 0b2", "1: '0b2' is not a value"},
             {"a = 2026-02-30", "1: '2026-02-30' is not a date or a time"},
             {"a = 2026-02-03x12:00", "1: '2026-02-03x12:00' is not a date or a time"},
             {"a = 2026-02-03T12:00+1:00", "1: '2026-02-03T12:00+1:00' is not a date or a time"},
             {"a = 2026-02-03T12:00Zx", "1: '2026-02-03T12:00Zx' is not a date or a time"},
             {"a = 12:00Z", "1: '12:00Z' is not a date or a time"},
             {"a = 24:00", "1: '24:00' is not a date or a time"},
             {"a = 12:00:00.1234567890x", "1: '12:00:00.1234567890x' is not a date or a time"},
             {"a = 1 # \x01", "1: control character in the comment"},
             {"# \r", "1: control character in the comment"},
             {"a = [1,\n2", "2: expected ',' or ']' in the array"},
             {"a = {b = 1", "1: expected ',' or '}' in the table"},
             {"[a\n", "1: expected ']' after the name of the table"},
             {"= 1", "1: expected a name"},
             {"a = {,}", "1: expected a name"},
             {"\na = \"\"\"x\n\n", "2: the string has no closing quote"},
             {"a = \"\"\"x\"\"\"\"\"\"", "1: expected the end of the line"},
             {"a = \"\"\"x\\ y\"\"\"", "1: unknown escape in the string"},
             {"a = [\"\"\"\n\n\"\"\", ?]", "3: expected a value"}})
        test::equal(error(text), expected);
    String deep("a = ");
    for (int i = 0; i < 50; i++)
        deep.push('[');
    test::equal(error(deep), "1: too many nested values");

    // Long names with dots also make tables inside each other.
    String name("a");
    for (int i = 0; i < 100'000; i++)
        name.append(".a");
    test::equal(error(text::concat("[", name, "]")), "1: too many nested tables");
    test::equal(error(text::concat(name, " = 1")), "1: too many nested tables");
    String mixed("x = ");
    for (int i = 0; i < 1000; i++)
        mixed.append("{a.a.a.a.a.a.a.a = ");
    test::equal(error(mixed), "1: too many nested values");
}};

static test::Case quotes{"quote", [] {
    Str all = "a\"\\\n\t\x01\x7f\u00e9";
    test::equal(toml::quote(all), "\"a\\\"\\\\\\n\\t\\u0001\\u007f\u00e9\"");
    test::equal(toml::parse(text::concat("x = ", toml::quote(all)))->find("x")->string, all);
}};
