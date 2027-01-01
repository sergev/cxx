#include "repository.hpp"
#include "temporary.hpp"
#include "test.hpp"

static const std::string checksum = "sha256:" + std::string(64, 'a');

TEST(index_round_trip) {
    std::string text = "[[version]]\nversion = \"0.1.0\"\nchecksum = \"" + checksum +
                       "\"\nyanked = true\ndependencies = {}\n\n[[version]]\nversion = \"0.2.1\"\n"
                       "checksum = \"" + checksum +
                       "\"\nyanked = false\ndependencies = { core = \"0.1.0\", sys = \"1.2.0\" }\n"
                       "linux-dependencies = { epoll = \"0.1.0\" }\n";
    auto index = parse_index(text, "f");
    CHECK(index && index->size() == 2);
    CHECK_EQUAL(format_index(*index), text);
    CHECK((*index)[0].yanked && (*index)[1].dependencies.size() == 2);
}

TEST(index_errors) {
    auto error = [](const std::string& text) {
        auto r = parse_index(text, "f");
        return r ? "no error" : r.error().message;
    };
    std::string entry = "[[version]]\nversion = \"0.1.0\"\nchecksum = \"" + checksum + "\"\n";
    CHECK_EQUAL(error(entry), "no error");
    CHECK_EQUAL(error(entry + entry), "version 0.1.0 appears twice in the index");
    CHECK_EQUAL(error(entry + "signature = \"x\"\n"), "unknown key 'signature' in the index");
    CHECK_EQUAL(error(entry + "yanked = 1\n"), "wrong value for 'yanked' in the index");
    CHECK_EQUAL(error(entry + "dependencies = { a = \"x\" }\n"),
                "wrong value for 'dependencies' in the index");
    CHECK_EQUAL(error("[[version]]\nversion = \"0.1.0\"\n"),
                "an entry of the index has no version or no checksum");
}

TEST(settings) {
    Temporary t;
    CHECK_EQUAL(*repository_directory(t.dir), t.dir + "/repo");
    t.write("config.toml", "[repository]\ndefault = \"/some/where\"\n");
    CHECK_EQUAL(*repository_directory(t.dir), "/some/where");
    t.write("config.toml", "[repository]\ndefault = \"https://x\"\n");
    CHECK_EQUAL(repository_directory(t.dir).error().message,
                "remote repositories are not supported yet");
    t.write("config.toml", "[repository]\ndefault = \"repo\"\n");
    CHECK_EQUAL(repository_directory(t.dir).error().message, "'default' must be an absolute path");
    t.write("config.toml", "[repo]\n");
    CHECK_EQUAL(repository_directory(t.dir).error().message, "unknown setting 'repo'");
}
