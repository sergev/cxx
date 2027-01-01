import core;
import fmt;
import test;
import text;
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
             {"a.b = 1", "1: names with dots are not supported here; use a [table]"},
             {"a =", "1: expected a value"},
             {"a = 1 2", "1: expected the end of the line"},
             {"a = \"b", "1: the string has no closing quote"},
             {"a = \"b\nc\"", "1: the string has no closing quote"},
             {"a = \"\\", "1: unknown escape in the string"},
             {"a = \"\\u12\"", "1: wrong character code in the string"},
             {"a = \"\\ud800\"", "1: wrong character code in the string"},
             {"a = \"\x01\"", "1: control character in the string"},
             {"a = 1.5", "1: unsupported value '1.5'"},
             {"a = 012", "1: unsupported value '012'"},
             {"a = -", "1: unsupported value '-'"},
             {"a = 99999999999999999999", "1: unsupported value '99999999999999999999'"},
             {"a = [1,\n2", "2: expected ',' or ']' in the array"},
             {"a = {b = 1", "1: expected ',' or '}' in the table"},
             {"[a\n", "1: expected ']' after the name of the table"},
             {"= 1", "1: expected a name"},
             {"a = \"\"\"x\"\"\"", "1: strings of several lines are not supported"}})
        test::equal(error(text), expected);
    String deep("a = ");
    for (int i = 0; i < 50; i++)
        deep.push('[');
    test::equal(error(deep), "1: too many nested values");
}};

static test::Case quotes{"quote", [] {
    Str all = "a\"\\\n\t\x01\x7f\u00e9";
    test::equal(toml::quote(all), "\"a\\\"\\\\\\n\\t\\u0001\\u007f\u00e9\"");
    test::equal(toml::parse(text::concat("x = ", toml::quote(all)))->find("x")->string, all);
}};
