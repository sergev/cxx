#include "ninja.hpp"
#include "test.hpp"

static bool contains(const std::string& text, const std::string& part) {
    return text.find(part) != text.npos;
}

TEST(ninja_file) {
    Toolchain toolchain{.clang = "/llvm/clang++", .scan_deps = "", .ninja = "", .version = "", .sdk = "/sdk"};
    Unit b{0, SourceKind::library, "../b/src/lib.cppm", "", {"b", {}}, {}, "b/lib-1"};
    Unit x{1, SourceKind::partition, "src/x y.cppm", "", {"a:x", {"b"}}, {0}, "a/x y-2"};
    Unit a{1, SourceKind::library, "src/lib.cppm", "", {"a", {"a:x"}}, {1}, "a/lib-3"};
    Unit m{1, SourceKind::program, "src/$m.cpp", "", {"", {"a"}}, {2}, "a/m-4"};
    Plan plan{.directory = "build/debug", .units = {b, x, a, m}, .program = "build/debug/a"};
    std::string text = generate_ninja(plan, toolchain);

    CHECK(contains(text, "builddir = build/debug\n"));
    std::string bo = object_path(plan, b), bm = module_path(plan, b), am = module_path(plan, a);
    CHECK(contains(text, "build " + bo + " | " + bm + ": run || ../b/src/lib.cppm\n"));
    CHECK(contains(text, ": run | " + bm + " || src/x$ y.cppm\n"));
    CHECK_EQUAL(bo, "build/debug/obj/b/lib-1.o");
    CHECK(contains(text, "-c 'src/x y.cppm'"));
    CHECK(contains(text, "-c 'src/$$m.cpp'"));
    // main.cpp imports only `a`, but needs the modules behind it
    CHECK(contains(text, "-fmodule-file=b=" + bm + " '-fmodule-file=a:x="));
    CHECK(contains(text, "-fmodule-file=a=" + am + " -c 'src/$$m.cpp'"));
    CHECK(contains(text, "build build/debug/a: run " + bo));
    CHECK(contains(text, " -O0 -g "));

    plan.program = "";
    plan.profile = {3, false};
    text = generate_ninja(plan, toolchain);
    CHECK(!contains(text, "Linking"));
    CHECK(contains(text, " -O3 ") && !contains(text, " -g "));
}
