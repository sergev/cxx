#include "package.hpp"
#include "temporary.hpp"
#include "test.hpp"

TEST(source_files) {
    Temporary t;
    CHECK_EQUAL(find_sources(t.dir).error().message,
                "the package has no src/lib.cppm and no src/main.cpp");
    t.write("src/main.cpp", "");
    t.write("src/notes.txt", "");
    CHECK(find_sources(t.dir)->size() == 1);

    t.write("src/net/tcp.cppm", "");
    CHECK_EQUAL(find_sources(t.dir).error().file, t.dir + "/src/net/tcp.cppm");

    t.write("src/lib.cppm", "");
    t.write("src/a.cpp", "");
    auto sources = find_sources(t.dir);
    CHECK(sources && sources->size() == 4);
    CHECK((*sources)[0].kind == SourceKind::implementation);
    CHECK((*sources)[1].kind == SourceKind::library);
    CHECK((*sources)[2].kind == SourceKind::program);
    CHECK((*sources)[3].kind == SourceKind::partition);
    CHECK_EQUAL((*sources)[3].path, "src/net/tcp.cppm");

    t.write("src/io.macos.cpp", "");
    t.write("src/io.linux.cpp", "");
    sources = find_sources(t.dir);
    CHECK(sources && sources->size() == 5);
    CHECK_EQUAL((*sources)[1].path, os::is_macos ? "src/io.macos.cpp" : "src/io.linux.cpp");
}

// Creates a library with path dependencies on its neighbours.
static void library(const Temporary& t, const std::string& name,
                    std::initializer_list<std::string> dependencies) {
    std::string text = "[package]\nname = \"" + name + "\"\nversion = \"0.1.0\"\n[dependencies]\n";
    for (const auto& dependency : dependencies)
        text += dependency + " = { path = \"../" + dependency + "\" }\n";
    t.write(name + "/cxx.toml", text);
    t.write(name + "/src/lib.cppm", "");
}

TEST(package_graph) {
    Temporary t;
    library(t, "a", {"b", "c"});
    library(t, "b", {"d"});
    library(t, "c", {"d"});
    library(t, "d", {});
    auto packages = load_packages(t.dir + "/a");
    CHECK(packages);
    if (!packages)
        return;
    std::string order;
    for (const auto& package : *packages)
        order += package.manifest.name;
    CHECK_EQUAL(order, "dbca");

    library(t, "d", {"a"});
    auto r = load_packages(t.dir + "/a");
    CHECK_EQUAL(r.error().message, "packages depend on each other: a -> b -> d -> a");
    CHECK_EQUAL(r.error().file, t.dir + "/d/cxx.toml");
    CHECK(r.error().line == 5);
}

TEST(package_graph_errors) {
    Temporary t;
    library(t, "a", {"b"});
    CHECK(load_packages(t.dir + "/a").error().message.starts_with("dependency 'b': cannot open"));
    t.write("b/x", "");
    CHECK(load_packages(t.dir + "/a").error().message.starts_with("dependency 'b' has no cxx.toml"));

    t.write("b/cxx.toml", "[package]\nname = \"c\"\nversion = \"0.1.0\"\n");
    CHECK_EQUAL(load_packages(t.dir + "/a").error().message,
                "dependency 'b' is a package called 'c'");
    t.write("b/cxx.toml", "[package]\nname = \"b\"\nversion = \"0.1.0\"\n");
    t.write("b/src/main.cpp", "");
    CHECK_EQUAL(load_packages(t.dir + "/a").error().message, "dependency 'b' is not a library");

    // two packages called `c`
    library(t, "a", {"b", "c"});
    library(t, "b", {});
    library(t, "c", {});
    t.write("b/cxx.toml",
            "[package]\nname = \"b\"\nversion = \"0.1.0\"\n[dependencies]\nc = {path = \"c\"}\n");
    t.write("b/c/cxx.toml", "[package]\nname = \"c\"\nversion = \"0.1.0\"\n");
    t.write("b/c/src/lib.cppm", "");
    CHECK_EQUAL(load_packages(t.dir + "/a").error().message,
                "two different packages are called 'c'");

    t.write("b/cxx.toml",
            "[package]\nname = \"b\"\nversion = \"0.1.0\"\n[dependencies]\nx = \"1\"\n");
    CHECK_EQUAL(load_packages(t.dir + "/a").error().message,
                "package 'x', needed by 'b', is not in the repository");
}

TEST(package_root) {
    Temporary t;
    library(t, "a", {});
    CHECK_EQUAL(*find_package_root(t.dir + "/a/src"), t.dir + "/a");
    CHECK(!find_package_root("/"));
}
