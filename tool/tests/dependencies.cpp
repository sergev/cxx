import core;
import cxx;
import test;
import text;

using namespace cxx;

static constexpr Str start = "[package]\nname = \"app\"\nversion = \"0.1.0\"\n";

// The part after `start`.
static String added(Str rest, Str name, bool is_dev = false) {
    auto result = add_dependency(text::concat(start, rest), "cxx.toml", name, "0.1", is_dev);
    return result ? String(result->as_str().slice_from(start.size())) : result.error().message.clone();
}

static String removed(Str rest, Str name) {
    auto result = remove_dependency(text::concat(start, rest), "cxx.toml", name);
    return result ? String(result->as_str().slice_from(start.size())) : result.error().message.clone();
}

static String changed(Str rest, Str name) {
    auto result = change_requirement(text::concat(start, rest), "cxx.toml", name, "0.2");
    return result ? String(result->as_str().slice_from(start.size())) : result.error().message.clone();
}

static test::Case add{"add_dependency", [] {
    test::equal(added("\n[dependencies]\n", "io"), "\n[dependencies]\nio = \"0.1\"\n");
    // In order, and a comment stays with the line below it.
    test::equal(added("[dependencies]\na = \"1\" # A\n# C\nc = \"1\"\n\n[features]\n", "b"),
                "[dependencies]\na = \"1\" # A\nb = \"0.1\"\n# C\nc = \"1\"\n\n[features]\n");
    test::equal(added("[dependencies]\n# B\nb = \"1\"\n", "a"),
                "[dependencies]\na = \"0.1\"\n# B\nb = \"1\"\n");
    // The others are not in order.
    test::equal(added("[dependencies]\nc = \"1\"\na = \"1\"\n\n[features]\n", "b"),
                "[dependencies]\nc = \"1\"\na = \"1\"\nb = \"0.1\"\n\n[features]\n");
    // Values of several lines
    test::equal(added("[dependencies]\na = { version = \"1\", features = [\n  \"x\",\n] }\n", "b"),
                "[dependencies]\na = { version = \"1\", features = [\n  \"x\",\n] }\nb = \"0.1\"\n");
    // No such section yet, and no end of the last line
    test::equal(added("", "io"), "\n[dependencies]\nio = \"0.1\"\n");
    test::equal(added("[dependencies]\nio = \"0.1\"", "test", true),
                "[dependencies]\nio = \"0.1\"\n\n[dev-dependencies]\ntest = \"0.1\"\n");
    test::equal(added("[dependencies]\na = \"1\"", "b"), "[dependencies]\na = \"1\"\nb = \"0.1\"\n");
    // Sections for single packages
    test::equal(added("[dependencies.a]\nversion = \"1\"\n", "b"),
                "[dependencies.a]\nversion = \"1\"\n\n[dependencies]\nb = \"0.1\"\n");
    test::equal(added("[dependencies]\nc = \"1\"\n[dependencies.a]\nversion = \"1\"\n", "b"),
                "[dependencies]\nb = \"0.1\"\nc = \"1\"\n[dependencies.a]\nversion = \"1\"\n");
    test::equal(added("[dependencies]\r\na = \"1\"\r\n", "b"),
                "[dependencies]\r\na = \"1\"\r\nb = \"0.1\"\r\n");
}};

static test::Case remove{"remove_dependency", [] {
    test::equal(removed("[dependencies]\n# A\na = \"1\" # x\nb = \"1\"\n", "a"),
                "[dependencies]\n# A\nb = \"1\"\n");
    test::equal(removed("[dependencies]\na = { version = \"1\", features = [\n  \"x\",\n] }\nb = \"1\"\n", "a"),
                "[dependencies]\nb = \"1\"\n");
    test::equal(removed("[dependencies.a]\nversion = \"1\"\nfeatures = [\"x\"]\n\n[dependencies.b]\nversion = \"1\"\n", "a"),
                "\n[dependencies.b]\nversion = \"1\"\n");
    test::equal(removed("[target.macos.dependencies]\na = \"1\"\n[target.linux.dependencies]\na = \"1\"\n", "a"),
                "[target.macos.dependencies]\n[target.linux.dependencies]\n");
}};

static test::Case change{"change_requirement", [] {
    test::equal(changed("[dependencies]\nb = \"0.1\"\na = \"0.1\" # \"0.1\"\n", "a"),
                "[dependencies]\nb = \"0.1\"\na = \"0.2\" # \"0.1\"\n");
    test::equal(changed("[dependencies]\na = { features = [\"x\"], version = \"0.1\" }\n", "a"),
                "[dependencies]\na = { features = [\"x\"], version = \"0.2\" }\n");
    test::equal(changed("[dependencies]\na = '0.1'\n", "a"),
                "'a' is written in a way that cxx cannot change");
    test::equal(requirement_text({0, 1, 0}), "0.1");
    test::equal(requirement_text({1, 2, 3}), "1.2.3");
}};
