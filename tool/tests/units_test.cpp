#include "test.hpp"
#include "units.hpp"

// Package `a`, which depends on `b` but not on `c`.
static std::vector<Package> two_packages() {
    Package b{"/w/b", {.file = "/w/b/cxx.toml", .name = "b"}, {{SourceKind::library, "src/lib.cppm"}, {SourceKind::program, "src/main.cpp"}}};
    Package a{"/w/a", {.file = "/w/a/cxx.toml", .name = "a"}, {{SourceKind::library, "src/lib.cppm"}, {SourceKind::program, "src/main.cpp"}}};
    a.manifest.dependencies.push_back({.name = "b"});
    return {b, a};
}

static std::string error(const std::vector<Unit>& units) {
    auto r = check_modules(two_packages(), units);
    return r ? "no error" : r.error().message;
}

TEST(listed_units) {
    auto units = list_units(two_packages());
    CHECK(units.size() == 3);
    CHECK_EQUAL(units[0].path, "../b/src/lib.cppm");
    CHECK_EQUAL(units[1].path, "src/lib.cppm");
    CHECK_EQUAL(units[2].path, "src/main.cpp");
}

TEST(module_checks) {
    Unit b{0, SourceKind::library, "../b/src/lib.cppm", "", {"b", {}}};
    Unit a{1, SourceKind::library, "src/lib.cppm", "", {"a", {"b", "a:x"}}};
    Unit x{1, SourceKind::partition, "src/x.cppm", "", {"a:x", {}}};
    Unit i{1, SourceKind::implementation, "src/i.cpp", "", {"", {"a", "b"}}};
    Unit m{1, SourceKind::program, "src/main.cpp", "", {"", {"a", "b"}}};
    CHECK_EQUAL(error({b, a, x, i, m}), "no error");

    CHECK_EQUAL(error({b, a}), "module 'a' has no partition ':x'");
    CHECK_EQUAL(error({b, m}), "this package has no library to import");
    CHECK_EQUAL(error({b, a, x, x}), "module 'a:x' is also defined in 'src/x.cppm'");

    auto with = [](Unit unit, ModuleInfo module) { return unit.module = module, unit; };
    CHECK_EQUAL(error({with(a, {"z", {}})}), "the library of package 'a' must be the module 'a'");
    CHECK_EQUAL(error({with(x, {"b:x", {}})}), "this file must be a partition of the module 'a'");
    CHECK_EQUAL(error({with(i, {"", {"b"}})}), "this file must belong to the module 'a'");
    CHECK_EQUAL(error({with(m, {"m", {}})}), "src/main.cpp cannot define a module");
    CHECK_EQUAL(error({b, with(m, {"", {"b", "c"}})}),
                "module 'c' is imported, but is not in [dependencies]");
    CHECK_EQUAL(error({with(b, {"b", {"a"}})}),
                "module 'a' is imported, but is not in [dependencies]");
}

TEST(lines_of_imports) {
    const char* text = "module;\nexport module a;\n  import b:x;\nexport import  b ;\nimport :p;\n";
    CHECK(find_line(text, "module", "") == 2);
    CHECK(find_line(text, "import", "b") == 4);
    CHECK(find_line(text, "import", ":p") == 5);
    CHECK(find_line(text, "import", "c") == 0);
    CHECK(find_line("import bb;\nimport b;", "import", "b") == 2);
}

TEST(sorted_units) {
    Unit a{0, SourceKind::library, "a", "", {"a", {"a:x", "a:y"}}};
    Unit m{0, SourceKind::program, "m", "", {"", {"a"}}};
    Unit x{0, SourceKind::partition, "x", "", {"a:x", {"a:y"}}};
    Unit y{0, SourceKind::partition, "y", "", {"a:y", {}}};
    auto r = sort_units({a, m, x, y}, "/w");
    CHECK(r);
    std::string order;
    for (const auto& unit : *r)
        order += unit.path;
    CHECK_EQUAL(order, "yxam");
    CHECK((*r)[2].dependencies == std::vector<std::size_t>({1, 0}));

    y.module.imports = {"a:x"};
    auto cycle = sort_units({a, m, x, y}, "/w");
    CHECK_EQUAL(cycle.error().message, "modules import each other: a:x -> a:y -> a:x");
    CHECK_EQUAL(cycle.error().file, "/w/x");
}

TEST(result_names) {
    auto names = [](const std::string& compiler, const std::string& b_hash) {
        std::vector<Unit> units = {{0, SourceKind::library, "../b/src/lib.cppm", b_hash},
                                   {1, SourceKind::implementation, "src/x/i.cpp", "1"},
                                   {1, SourceKind::program, "src/main.cpp", "1", {}, {0}}};
        name_results(two_packages(), units, compiler);
        return units;
    };
    auto first = names("clang", "1"), edited = names("clang", "2"), other = names("gcc", "1");
    CHECK(first[0].result.starts_with("b/lib-"));
    CHECK(first[1].result.starts_with("a/i-") && first[1].result.size() == 4 + 16);
    CHECK(first[0].result != edited[0].result);
    CHECK(first[1].result == edited[1].result);
    CHECK(first[2].result != edited[2].result);
    for (int i = 0; i < 3; i++)
        CHECK(first[i].result != other[i].result);
}
