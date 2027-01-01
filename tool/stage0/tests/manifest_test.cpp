#include "manifest.hpp"
#include "test.hpp"

static const std::string package = "[package]\nname = \"greet\"\nversion = \"0.1.0\"\n";

static std::string error(const std::string& text) {
    auto r = parse_manifest(text, "f");
    return r ? "no error" : std::to_string(r.error().line) + ": " + r.error().message;
}

TEST(manifest_from_readme) {
    auto r = parse_manifest(package + R"(description = "Friendly greetings"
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
)",
                            "f");
    CHECK(r);
    if (!r)
        return;
    CHECK_EQUAL(r->name, "greet");
    CHECK_EQUAL(r->license, "MIT");
    CHECK(r->dependencies.size() == 3 && r->dev_dependencies.size() == 1);
    CHECK_EQUAL(r->find_dependency("core")->version, "0.1");
    CHECK_EQUAL(r->find_dependency("text")->path, "../text");
    CHECK_EQUAL(r->find_dependency("color")->tag, "v0.3.0");
    CHECK(!r->find_dependency("test") && r->find_dependency("test", true));
    CHECK(r->release_profile.opt_level == 3 && !r->release_profile.debug);
    CHECK(r->debug_profile.opt_level == 0 && r->debug_profile.debug);
    CHECK(r->macos_dependencies.empty() && r->linux_dependencies.size() == 1);
    CHECK(r->features.size() == 2 && r->find_feature("unicode") && !r->find_feature("x"));
}

TEST(package_names) {
    for (auto name : {"a", "core", "x86_64", "stdio", "std_extra", "news"})
        CHECK_EQUAL(check_package_name(name), "");
    for (auto name : {"", "1a", "_a", "A", "a-b", "a.b", "a/b", "a__b", "std", "std2", "new",
                      "import", "module", "main", "co_await"})
        CHECK(!check_package_name(name).empty());
}

TEST(manifest_errors) {
    CHECK_EQUAL(error(""), "0: the section [package] is missing");
    CHECK_EQUAL(error("[package]\nname = \"a\"\n"), "1: 'version' is missing in [package]");
    CHECK_EQUAL(error(package + "licence = \"MIT\"\n"), "4: unknown key 'licence' in [package]");
    CHECK_EQUAL(error(package + "[dependancies]\n"),
                "4: unknown key 'dependancies' in the manifest");
    CHECK_EQUAL(error("[package]\nname = 1\n"), "2: 'name' must be a string");
    CHECK_EQUAL(error("[package]\nname = \"std\"\n"),
                "2: 'std' cannot be a package name: 'std' is reserved for the C++ standard "
                "library");
    for (auto version : {"1", "1.2", "1.2.3.4", "01.2.3", "1.2.x", "1.2.3-beta", ""})
        CHECK_EQUAL(error("[package]\nname = \"a\"\nversion = \"" + std::string(version) + "\"\n"),
                    "3: '" + std::string(version) + "' is not a version such as '0.1.0'");
    auto dependency = [](const std::string& line) { return error(package + "[dependencies]\n" + line); };
    CHECK_EQUAL(dependency("a = \"1.x\""), "5: '1.x' is not a version such as '0.1'");
    CHECK_EQUAL(dependency("a = 1"), "5: dependency 'a' must be a version or a table");
    CHECK_EQUAL(dependency("a = {}"), "5: dependency 'a' needs one of 'version', 'path' and 'git'");
    CHECK_EQUAL(dependency("a = {path = \"\"}"), "5: 'path' is empty");
    CHECK_EQUAL(dependency("a = {git = \"x\"}"),
                "5: 'git' and 'tag' must be used together in dependency 'a'");
    CHECK_EQUAL(dependency("a = {path = \"x\", tag = \"y\"}"),
                "5: 'git' and 'tag' must be used together in dependency 'a'");
    CHECK_EQUAL(dependency("a = {version = \"1\", path = \"x\"}"),
                "5: dependency 'a' needs one of 'version', 'path' and 'git'");
    CHECK_EQUAL(dependency("a = {version = \"x\"}"), "5: 'x' is not a version such as '0.1'");
    CHECK_EQUAL(dependency("a = {version = \"1\", features = [\"b\", \"c\"]}"), "no error");
    CHECK_EQUAL(dependency("greet = \"1\""), "5: the package depends on itself");
    CHECK_EQUAL(error(package + "[features]\na = [\"b\"]\n"),
                "5: feature 'a' must list names of other features");
    CHECK_EQUAL(error(package + "[target.windows]\n"), "4: unknown key 'windows' in [target]");
    CHECK_EQUAL(error(package + "[dependencies]\na = \"1\"\n[target.linux.dependencies]\na = \"1\"\n"),
                "7: dependency 'a' is already in [dependencies]");
    CHECK_EQUAL(error(package + "[profile.release]\nopt-level = 4\n"),
                "5: 'opt-level' must be from 0 to 3");
}
