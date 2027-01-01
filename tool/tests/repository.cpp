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
    test::equal(*repository_location(home.path()), default_repository);
    test::check(check_address(default_repository).is_empty());
    for (auto [text, expected] : std::initializer_list<Str[2]>{
             {"[repository]\ndefault = \"/some/where\"\n", "/some/where"},
             {"[repository]\ndefault = \"https://x/y//\"\n", "https://x/y"},
             {"[repository]\ndefault = \"http://x\"\n",
              "only the local machine can be used without 'https://'"},
             {"[repository]\ndefault = \"repo\"\n",
              "'default' must be an absolute path or an address with 'https://'"},
             {"[repository]\n", default_repository},
             {"[repo]\n", "unknown setting 'repo'"}}) {
        *fs::write_text(home.join("config.toml"), text);
        auto r = repository_location(home.path());
        test::equal(r ? *r : r.error().message, expected);
    }
}};

static test::Case addresses{"addresses of repositories", [] {
    for (Str good : std::initializer_list<Str>{
             "https://example.com", "https://example.com:8080/a/b", "http://localhost",
             "http://localhost:80/x", "http://127.0.0.1:1", "http://[::1]:1/"})
        test::equal(check_address(good), "");
    for (auto& [address, reason] : std::initializer_list<Str[2]>{
             {"ftp://x", "the address must start with 'https://'"},
             {"https://", "the address has no host"},
             {"https:///x", "the address has no host"},
             {"https://me@x", "the address must not contain a user name"},
             {"https://x/?a", "the address must not contain '?' or '#'"},
             {"https://x/a b", "the address contains a character that is not allowed"},
             {"http://localhost.example.com", "only the local machine can be used without 'https://'"},
             {"http://127.0.0.11", "only the local machine can be used without 'https://'"}})
        test::equal(check_address(address), reason);
}};
