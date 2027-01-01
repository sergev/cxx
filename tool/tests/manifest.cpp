import core;
import cxx;
import fmt;
import test;
import text;

using namespace cxx;

static constexpr Str start = "[package]\nname = \"greet\"\nversion = \"0.1.0\"\n";

static String error(Str text) {
    auto r = parse_manifest(text, "f");
    return r ? String("no error") : fmt::format("{}: {}", r.error().line, r.error().message);
}

static test::Case readme{"the manifest from the README", [] {
    auto r = parse_manifest(text::concat(start, R"(description = "Friendly greetings"
license = "MIT"

[dependencies]
core = "0.1"                                    # from the repository
text = { path = "../text" }                     # from a local directory
color = { git = "https://example.com/color.git", tag = "v0.3.0" }

[dev-dependencies]                              # only for tests and examples
test = "0.1"

[features]
default = []
unicode = []                                    # defines CXX_FEATURE_UNICODE

[target.linux.dependencies]                     # only on Linux
epoll = "0.1"

[profile.release]
opt-level = 3
debug = false
)"),
                            "f");
    if (!r)
        return test::fail(r.error().message);
    test::equal(r->name, "greet");
    test::equal(r->license, "MIT");
    test::check(r->dependencies.size() == 3 && r->dev_dependencies.size() == 1);
    test::equal(r->find_dependency("core")->version, "0.1");
    test::equal(r->find_dependency("text")->path, "../text");
    test::equal(r->find_dependency("color")->tag, "v0.3.0");
    test::check(!r->find_dependency("test") && r->find_dependency("test", true));
    test::check(r->release_profile.opt_level == 3 && !r->release_profile.debug);
    test::check(r->debug_profile.opt_level == 0 && r->debug_profile.debug);
    test::check(r->macos_dependencies.is_empty() && r->linux_dependencies.size() == 1);
    test::check(r->features.size() == 2 && r->find_feature("unicode") && !r->find_feature("x"));
}};

static test::Case names{"check_package_name", [] {
    for (Str name : std::initializer_list<Str>{"a", "core", "x86_64", "stdio", "std_extra", "news"})
        test::equal(check_package_name(name), "");
    for (Str name : std::initializer_list<Str>{"", "1a", "_a", "A", "a-b", "a.b", "a/b", "a__b", "std",
                                               "std2", "new", "import", "module", "main", "co_await"})
        test::check(!check_package_name(name).is_empty());
}};

static test::Case errors{"errors in a manifest", [] {
    test::equal(error(""), "0: the section [package] is missing");
    test::equal(error("x"), "1: expected '=' after 'x'");
    test::equal(error("package = 1"), "1: 'package' must be a table");
    test::equal(error("[package]\nname = \"a\"\n"), "1: 'version' is missing in [package]");
    test::equal(error("[package]\nname = 1\n"), "2: 'name' must be a string");
    test::equal(error("[package]\nname = \"std\"\n"),
                "2: 'std' cannot be a package name: 'std' is reserved for the C++ standard library");
    for (Str version : std::initializer_list<Str>{"1", "1.2", "1.2.3.4", "01.2.3", "1.2.x", "1.2.3-beta", ""})
        test::equal(error(fmt::format("[package]\nname = \"a\"\nversion = \"{}\"\n", version)),
                    fmt::format("3: '{}' is not a version such as '0.1.0'", version));
    for (auto [lines, expected] : std::initializer_list<Str[2]>{
             {"licence = \"MIT\"\n", "4: unknown key 'licence' in [package]"},
             {"[dependancies]\n", "4: unknown key 'dependancies' in the manifest"},
             {"[features]\na = [\"b\"]\n", "5: feature 'a' must list names of other features"},
             {"[features]\na-b = []\n",
              "5: 'a-b' cannot be the name of a feature: only lowercase letters, digits and underscores "
              "are allowed"},
             {"[target.windows]\n", "4: unknown key 'windows' in [target]"},
             {"[dependencies]\na = \"1\"\n[target.linux.dependencies]\na = \"1\"\n",
              "7: dependency 'a' is already in [dependencies]"},
             {"[profile.release]\nopt-level = 4\n", "5: 'opt-level' must be from 0 to 3"}})
        test::equal(error(text::concat(start, lines)), expected);
    for (auto [line, expected] : std::initializer_list<Str[2]>{
             {"a = \"1.x\"", "5: '1.x' is not a version such as '0.1'"},
             {"a = 1", "5: dependency 'a' must be a version or a table"},
             {"a = {}", "5: dependency 'a' needs one of 'version', 'path' and 'git'"},
             {"a = {path = \"\"}", "5: 'path' is empty"},
             {"a = {git = \"x\"}", "5: 'git' and 'tag' must be used together in dependency 'a'"},
             {"a = {path = \"x\", tag = \"y\"}", "5: 'git' and 'tag' must be used together in dependency 'a'"},
             {"a = {version = \"1\", path = \"x\"}",
              "5: dependency 'a' needs one of 'version', 'path' and 'git'"},
             {"a = {version = \"x\"}", "5: 'x' is not a version such as '0.1'"},
             {"a = {version = \"1\", features = [\"b\", \"c\"]}", "no error"},
             {"A = \"1\"", "5: 'A' cannot be a package name: it must start with a lowercase letter"},
             {"greet = \"1\"", "5: the package depends on itself"}})
        test::equal(error(text::concat(start, "[dependencies]\n", line)), expected);
}};
