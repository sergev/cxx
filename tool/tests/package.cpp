import core;
import cxx;
import fmt;
import fs;
import sys;
import test;
import text;

using namespace cxx;
namespace os = cxx::os;

namespace {

// A directory for packages. They have only `path` dependencies, because those from a repository
// would come from the ~/.cxx of whoever runs the tests. tests/e2e.sh has tests for them.
class Example {
    fs::TemporaryDirectory directory_ = *fs::TemporaryDirectory::create();

public:
    String path = *fs::real_path(directory_.path());

    void write(Str name, Str text) const {
        String file = fs::join(path, name);
        *os::make_directories(*fs::parent(file));
        *os::write_file(file, text);
    }
    // Creates a library with path dependencies on its neighbors.
    void library(Str name, std::initializer_list<Str> dependencies) const {
        String text = fmt::format("[package]\nname = \"{}\"\nversion = \"0.1.0\"\n[dependencies]\n", name);
        for (Str dependency : dependencies)
            fmt::append(text, "{} = {{ path = \"../{}\" }}\n", dependency, dependency);
        write(fs::join(name, "cxx.toml"), text);
        write(fs::join(name, "src/lib.cppm"), "");
    }
    String error_of_a() const {
        auto r = load_packages(fs::join(path, "a"));
        return r ? String("no error") : r.error().message.clone();
    }
};

}  // namespace

static test::Case sources{"find_sources", [] {
    Example e;
    test::equal(find_sources(e.path).error().message, "the package has no src/lib.cppm and no src/main.cpp");
    e.write("src/main.cpp", "");
    e.write("src/notes.txt", "");
    test::equal(find_sources(e.path)->size(), 1u);
    e.write("src/net/tcp.cppm", "");
    test::equal(find_sources(e.path).error().file, fs::join(e.path, "src/net/tcp.cppm"));

    e.write("src/lib.cppm", "");
    e.write("src/a.cpp", "");
    e.write("src/io.macos.cpp", "");
    e.write("src/io.linux.cpp", "");
    auto sources = *find_sources(e.path);
    String paths;
    for (const Source& source : sources)
        fmt::append(paths, "{}:{} ", source.path, static_cast<i32>(source.kind));
    test::equal(paths, fmt::format("src/a.cpp:3 src/io.{}.cpp:3 src/lib.cppm:0 src/main.cpp:1 "
                                   "src/net/tcp.cppm:2 ",
                                   sys::system == sys::System::macos ? Str("macos") : Str("linux")));
}};

static test::Case graph{"load_packages", [] {
    Example e;
    e.library("a", {"b", "c"});
    e.library("b", {"d"});
    e.library("c", {"d"});
    e.library("d", {});
    auto packages = load_packages(fs::join(e.path, "a"));
    if (!packages)
        return test::fail(packages.error().message);
    String order;
    for (const Package& package : *packages)
        order.append(package.manifest.name);
    test::equal(order, "dbca");

    e.library("d", {"a"});
    auto r = load_packages(fs::join(e.path, "a"));
    test::equal(r.error().message, "packages depend on each other: a -> b -> d -> a");
    test::equal(r.error().file, fs::join(e.path, "d/cxx.toml"));
    test::equal(r.error().line, 5);
}};

static test::Case graph_errors{"errors of load_packages", [] {
    Example e;
    e.library("a", {"b"});
    test::check(text::starts_with(e.error_of_a(), "dependency 'b': cannot open"));
    e.write("b/x", "");
    test::check(text::starts_with(e.error_of_a(), "dependency 'b' has no cxx.toml"));
    e.write("b/cxx.toml", "[package]\nname = \"c\"\nversion = \"0.1.0\"\n");
    test::equal(e.error_of_a(), "dependency 'b' is a package called 'c'");
    e.write("b/cxx.toml", "[package]\nname = \"b\"\nversion = \"0.1.0\"\n");
    e.write("b/src/main.cpp", "");
    test::equal(e.error_of_a(), "dependency 'b' is not a library");

    // two packages called `c`
    e.library("a", {"b", "c"});
    e.library("b", {});
    e.library("c", {});
    e.write("b/cxx.toml", "[package]\nname = \"b\"\nversion = \"0.1.0\"\n[dependencies]\nc = {path = \"c\"}\n");
    e.write("b/c/cxx.toml", "[package]\nname = \"c\"\nversion = \"0.1.0\"\n");
    e.write("b/c/src/lib.cppm", "");
    test::equal(e.error_of_a(), "two different packages are called 'c'");
}};

static test::Case root{"find_package_root", [] {
    Example e;
    e.library("a", {});
    test::equal(*find_package_root(fs::join(e.path, "a/src")), fs::join(e.path, "a"));
    test::check(!find_package_root("/"));
}};
