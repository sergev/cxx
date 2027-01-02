import core;
import collections;
import fmt;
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

static test::Case writing{"writing", [] {
    json::Value root;
    root.set("name", "a \"b\"");
    root.set("name", text::String("Ann"));  // in the same place
    root.set("age", 31);
    root.set("size", 1.5);
    root.set("big", core::max_of<core::u64>);
    root.set("small", -1e-7);
    root.set("good", true);
    root.set("nothing", core::none);
    root.set("maybe", core::Option<int>(5));
    root.set("not", core::Option<int>());
    root.set("tags", collections::Vec<Str>{"x", "y"});
    root.set("empty", json::Value{.kind = json::Kind::array});
    root.find_or_insert("deep").find_or_insert("er").set("z", json::Value());
    json::Value item;
    item.push(1);
    item.push("two").string.push('!');
    root.set("list", item.clone()).push(core::move(item));
    const Str line =
        R"({"name": "Ann", "age": 31, "size": 1.5, "big": 18446744073709551615, "small": -1e-7, )"
        R"("good": true, "nothing": null, "maybe": 5, "not": null, "tags": ["x", "y"], )"
        R"("empty": [], "deep": {"er": {"z": null}}, "list": [1, "two!", [1, "two!"]]})";
    test::equal(fmt::format("{}", root), line);
    test::equal(fmt::format("{}", *json::parse(line)), line);
    test::equal(fmt::format("{}", *json::parse(root.to_lines())), line);
    test::equal(fmt::format("{}", root.clone()), line);

    test::equal(json::parse(R"({"a": [1, {"b": [], "c": {}}], "d": "\n"})")->to_lines(),
                "{\n  \"a\": [\n    1,\n    {\n      \"b\": [],\n      \"c\": {}\n    }\n  ],\n"
                "  \"d\": \"\\n\"\n}\n");
    test::equal(json::Value().to_lines(), "null\n");

    auto twice = *json::parse(R"({"a": 1, "b": 2, "a": 3})");
    test::equal(twice.set("a", 4).key, "a");
    test::equal(fmt::format("{}", twice), R"({"a": 4, "b": 2, "a": 3})");
    test::check(twice.remove("a") && !twice.remove("a"));
    test::equal(fmt::format("{}", twice), R"({"b": 2})");
}};

static test::Case mistakes{"mistakes while writing", [] {
    test::panics([] { json::Value::make(1).set("a", 1); }, "not an object");
    test::panics([] { json::Value::make(1).push(1); }, "not an array");
    test::panics([] { json::Value::make(1e300 * 1e300); }, "no infinite numbers");
    test::panics([] { json::Value::make(__builtin_nan("")); }, "no NaN");
    for (Str bad : {Str(""), Str("01"), Str("1 "), Str("inf"), Str("1, 2")})
        test::panics([&] {
            (void)json::Value{.kind = json::Kind::number, .string = text::String(bad)}.to_lines();
        }, "is not a number");
}};
