#include "test.hpp"
#include "text.hpp"
#include "toml.hpp"

static std::string error(std::string_view text) {
    auto r = toml::parse(text, "f");
    return r ? "no error" : std::to_string(r.error().line) + ": " + r.error().message;
}

TEST(toml_values) {
    auto r = toml::parse(R"(# comment
title = "a \"b\" \u00e9\n"   # comment
path = 'C:\dir'
count = -12
"quoted key" = true

[package]
name = "greet"
list = [ "x", 'y', # comment
         "z", ]
[dependencies]
text = { path = "../text", deep = { a = 1 } }
none = {}
)",
                         "f");
    CHECK(r);
    if (!r)
        return;
    CHECK_EQUAL(r->find("title")->string, "a \"b\" \xc3\xa9\n");
    CHECK_EQUAL(r->find("path")->string, "C:\\dir");
    CHECK(r->find("count")->integer == -12);
    CHECK(r->find("quoted key")->boolean);
    auto package = r->find("package");
    CHECK(package && package->find("list")->items.size() == 3);
    CHECK(package->members[0].line == 8);
    auto text = r->find("dependencies")->find("text");
    CHECK_EQUAL(text->find("path")->string, "../text");
    CHECK(text->find("deep")->find("a")->integer == 1);
    CHECK(!r->find("missing"));
}

TEST(toml_headers) {
    auto r = toml::parse("[a.b]\nx = 1\n[a]\ny = 2\n[[v]]\nn = 1\n[v.sub]\nz = 1\n[[v]]\nn = 2\r\n", "f");
    CHECK(r);
    if (!r)
        return;
    CHECK(r->find("a")->find("b")->find("x")->integer == 1);
    CHECK(r->find("a")->find("y")->integer == 2);
    CHECK(r->find("v")->items.size() == 2);
    CHECK(r->find("v")->items[0].find("sub"));
    CHECK(r->find("v")->items[1].find("n")->integer == 2);
    CHECK_EQUAL(error("[a]\n[a.b]\n[a.c]\n"), "no error");
}

TEST(toml_errors) {
    CHECK_EQUAL(error("a = 1\na = 2\n"), "2: 'a' is already defined");
    CHECK_EQUAL(error("[a]\n[a]\n"), "2: 'a' is already defined");
    CHECK_EQUAL(error("[a]\n[[a]]\n"), "2: 'a' is already defined");
    CHECK_EQUAL(error("[[a]]\n[a]\n"), "2: 'a' is already defined");
    CHECK_EQUAL(error("a = {}\n[a.b]\n"), "2: 'a' is already defined");
    CHECK_EQUAL(error("a = [1]\n[[a]]\n"), "2: 'a' is already defined");
    CHECK_EQUAL(error("a = {b = 1, b = 2}"), "1: 'b' is already defined");
    CHECK_EQUAL(error("\na\n"), "2: expected '=' after 'a'");
    CHECK_EQUAL(error("a ="), "1: expected a value");
    CHECK_EQUAL(error("a = 1 2"), "1: expected the end of the line");
    CHECK_EQUAL(error("a = \"b"), "1: the string has no closing quote");
    CHECK_EQUAL(error("a = \"\\"), "1: unknown escape in the string");
    CHECK_EQUAL(error("a = 1.5"), "1: unsupported value '1.5'");
    CHECK_EQUAL(error("a = [1,\n2"), "2: expected ',' or ']' in the array");
    CHECK_EQUAL(error("a = {b = 1"), "1: expected ',' or '}' in the table");
    CHECK_EQUAL(error("[a\n"), "1: expected ']' after the name of the table");
    CHECK_EQUAL(error("= 1"), "1: expected a name");
    CHECK_EQUAL(error("a = \"\"\"x\"\"\""), "1: strings of several lines are not supported");
    CHECK_EQUAL(error("a = " + std::string(50, '[')), "1: too many nested values");
}

TEST(quoted_strings) {
    CHECK_EQUAL(quote("a\"\\\n\x01"), "\"a\\\"\\\\\\n\\u0001\"");
}
