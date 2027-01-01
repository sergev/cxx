import core;
import json;
import test;
import text;

using core::Str;

static test::Case values{"values", [] {
    auto r = json::parse(R"( {"a": [1, -2.5e3, true, null, 0], "b": {"c": "x\n\u00e9\ud83d\ude00\/"}, "d": [], "e": {}} )");
    test::equal(r->members.size(), 4u);
    test::equal(r->find("a")->items.size(), 5u);
    test::equal(r->find("a")->items[1].string, "-2.5e3");
    test::check(r->find("a")->items[2].boolean && r->find("a")->items[3].kind == json::Kind::null);
    test::equal(r->find("b")->find("c")->string, "x\n\u00e9\U0001f600/");
    test::check(!r->find("x"));
}};

static test::Case errors{"errors", [] {
    struct {
        Str text, message;
        core::usize position;
    } cases[] = {
        {"", "expected a value", 0},
        {"{", "expected a string", 1},
        {"[1,]", "expected a value", 3},
        {"[1 2]", "expected ',' or ']'", 3},
        {"{\"a\" 1}", "expected ':'", 5},
        {"{\"a\": 1 1}", "expected ',' or '}'", 8},
        {"\"a", "the string has no closing quote", 2},
        {"\"\\", "unknown escape in the string", 2},
        {"\"\\u12", "wrong character code in the string", 3},
        {"\"\\ud800\"", "wrong character code in the string", 7},
        {"\"\\udc00\"", "wrong character code in the string", 7},
        {"\"\\ud800\\u0041\"", "wrong character code in the string", 13},
        {"\"\\u+123\"", "wrong character code in the string", 3},
        {"\"\n\"", "control character in the string", 1},
        {"1 2", "extra text at the end", 2},
        {"nul", "expected a value", 0},
        {"{a: 1}", "expected a string", 1},
        {"01", "wrong number", 2},
        {"1.", "wrong number", 2},
        {"-", "wrong number", 1},
        {"1e+", "wrong number", 3},
    };
    for (auto& c : cases) {
        auto r = json::parse(c.text);
        if (r)
            test::fail(c.text);
        else {
            test::equal(r.error().message(), c.message);
            test::equal(r.error().position, c.position);
        }
    }
    text::String deep;
    for (int i = 0; i < 65; i++)
        deep.push('[');
    test::equal(json::parse(deep).error().message(), "too many nested values");
}};

static test::Case quotes{"quote", [] {
    Str all = "a\"\\\n\t\x01\u00e9";
    test::equal(json::quote(all), "\"a\\\"\\\\\\n\\t\\u0001\u00e9\"");
    test::equal(json::parse(json::quote(all))->string, all);
}};
