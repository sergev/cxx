import core;
import cxx;
import fmt;
import fs;
import test;
import text;

using namespace cxx;

static constexpr Str checksum =
    "sha256:aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";

static test::Case round_trip{"reading and writing an index", [] {
    String text = fmt::format(
        "[[version]]\nversion = \"0.1.0\"\nchecksum = \"{}\"\nyanked = true\ndependencies = {{}}\n\n"
        "[[version]]\nversion = \"0.2.1\"\nchecksum = \"{}\"\nyanked = false\n"
        "dependencies = {{ core = \"0.1.0\", sys = \"1.2.0\" }}\n"
        "linux-dependencies = {{ epoll = \"0.1.0\" }}\n",
        checksum, checksum);
    auto index = *parse_index(text, "f");
    test::equal(index.size(), 2u);
    test::equal(format_index(index), text);
    test::check(index[0].yanked && index[1].dependencies.size() == 2);
}};

static test::Case errors{"errors in an index", [] {
    auto error = [](Str text) {
        auto r = parse_index(text, "f");
        return r ? String("no error") : r.error().message.clone();
    };
    String entry = fmt::format("[[version]]\nversion = \"0.1.0\"\nchecksum = \"{}\"\n", checksum);
    test::equal(error(entry), "no error");
    test::equal(error(text::concat(entry, entry)), "version 0.1.0 appears twice in the index");
    test::equal(error(text::concat(entry, "signature = \"x\"\n")), "unknown key 'signature' in the index");
    test::equal(error(text::concat(entry, "yanked = 1\n")), "wrong value for 'yanked' in the index");
    test::equal(error(text::concat(entry, "dependencies = { a = \"x\" }\n")),
                "wrong value for 'dependencies' in the index");
    test::equal(error("[[version]]\nversion = \"0.1.0\"\n"),
                "an entry of the index has no version or no checksum");
}};

static test::Case settings{"config.toml", [] {
    auto home = *fs::TemporaryDirectory::create();
    test::equal(*repository_directory(home.path()), home.join("repo"));
    for (auto [text, expected] : std::initializer_list<Str[2]>{
             {"[repository]\ndefault = \"/some/where\"\n", "/some/where"},
             {"[repository]\ndefault = \"https://x\"\n", "remote repositories are not supported yet"},
             {"[repository]\ndefault = \"repo\"\n", "'default' must be an absolute path"},
             {"[repo]\n", "unknown setting 'repo'"}}) {
        *fs::write_text(home.join("config.toml"), text);
        auto r = repository_directory(home.path());
        test::equal(r ? *r : r.error().message, expected);
    }
}};
