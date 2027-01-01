#include "json.hpp"
#include "scan.hpp"
#include "temporary.hpp"
#include "test.hpp"

TEST(json_values) {
    auto r = json::parse(R"( {"a": [1, -2.5e3, true, null], "b": {"c": "x\n\u00e9\ud83d\ude00\/"}} )");
    CHECK(r);
    if (!r)
        return;
    CHECK(r->find("a")->items.size() == 4);
    CHECK_EQUAL(r->find("a")->items[1].string, "-2.5e3");
    CHECK_EQUAL(r->find("b")->find("c")->string, "x\n\xc3\xa9\xf0\x9f\x98\x80/");
    for (auto text : {"", "{", "[1,]", "{\"a\" 1}", "\"a", "\"\\", "\"\\u12", "\"\\ud800\"", "1 2",
                      "nul", "{a: 1}"})
        CHECK(!json::parse(text));
}

TEST(scan_output) {
    auto text = os::read_file("tests/data/p1689.json");
    CHECK(text);
    if (!text)
        return;
    auto r = parse_scan(*text);
    CHECK(r && r->size() == 4);
    CHECK_EQUAL((*r)[0].output, "greet-parse.o");
    CHECK_EQUAL((*r)[0].module.provides, "greet:parse");
    CHECK((*r)[0].module.imports.empty());
    CHECK_EQUAL((*r)[3].module.provides, "");
    CHECK((*r)[3].module.imports.size() == 2);
    CHECK_EQUAL((*r)[3].module.imports[0], "hello");
    CHECK(!parse_scan("{}"));
}

TEST(scan_files) {
    auto toolchain = find_toolchain();
    CHECK(toolchain);
    if (!toolchain)
        return;
    Temporary t;
    t.write("b.cpp", "module a;\nimport c;\n");
    t.write("my dir/a.cppm", "export module a;\nexport import :b;\n");
    auto r = scan(*toolchain, t.dir, {{"my dir/a.cppm"}, {"b.cpp"}}, t.dir + "/db.json");
    CHECK(r && r->size() == 2);
    if (!r)
        return;
    CHECK_EQUAL((*r)[0].provides, "a");
    CHECK_EQUAL((*r)[0].imports[0], "a:b");
    CHECK_EQUAL((*r)[1].provides, "");
    CHECK((*r)[1].imports.size() == 2);
}
