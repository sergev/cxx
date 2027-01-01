#include "select.hpp"
#include "temporary.hpp"
#include "test.hpp"

namespace {

// A repository that has only an index. "a 0.1.0: b 0.1, c 1" is a version with dependencies;
// "a 0.1.0 yanked:" one that is yanked.
class Example {
public:
    explicit Example(const std::vector<std::string>& versions) {
        for (const auto& text : versions) {
            auto colon = text.find(':'), space = text.find(' ');
            std::string name = text.substr(0, space), version = text.substr(space + 1, colon - space - 1);
            bool yanked = version.ends_with(" yanked");
            if (yanked)
                version.resize(version.size() - 7);
            std::string dependencies;
            for (auto at = colon + 2; at < text.size();) {
                auto end = std::min(text.find(", ", at), text.size()), gap = text.find(' ', at);
                dependencies += (dependencies.empty() ? "" : ", ") + text.substr(at, gap - at) +
                                " = \"" + text.substr(gap + 1, end - gap - 1) + "\"";
                at = end + 2;
            }
            index_[name] += "[[version]]\nversion = \"" + version + "\"\nchecksum = \"" +
                            checksum(version) + "\"\nyanked = " + (yanked ? "true" : "false") +
                            "\ndependencies = { " + dependencies + " }\n";
        }
        for (const auto& [name, text] : index_)
            files_.write("index/" + name + ".toml", text);
    }

    static std::string checksum(const std::string& version) {
        return "sha256:" + version + std::string(64 - version.size(), '0');
    }

    // The selected versions as "a 0.1.0, b 0.2.0", or the error.
    std::string select(const std::vector<std::pair<std::string, std::string>>& requirements,
                       const LockedVersions& locked = {}, bool keep = false,
                       const std::string& local = "") {
        Repository repository(files_.dir);
        Selector selector(repository, locked, keep);
        for (const auto& [name, version] : requirements)
            selector.add({name, *parse_version(version, 1), "app"});
        auto result = selector.run([&](const Requirement& r) { return Result<bool>(r.name == local); });
        if (!result)
            return result.error().message;
        std::string text;
        for (const auto& selected : *result)
            text += (text.empty() ? "" : ", ") + selected.name + " " + selected.entry.version.text();
        return text;
    }

private:
    std::map<std::string, std::string> index_;
    Temporary files_;
};

}  // namespace

TEST(selection_takes_the_lowest_that_works) {
    Example e({"a 0.1.0:", "a 0.1.1:", "a 0.1.5:", "a 0.2.0:", "b 1.0.0: a 0.1.1", "b 1.4.0: a 0.1.5"});
    CHECK_EQUAL(e.select({{"a", "0.1"}}), "a 0.1.0");
    CHECK_EQUAL(e.select({{"a", "0.1.2"}}), "a 0.1.5");  // 0.1.2 does not exist
    CHECK_EQUAL(e.select({{"a", "0.1"}, {"b", "1"}}), "a 0.1.1, b 1.0.0");
    CHECK_EQUAL(e.select({{"b", "1"}, {"a", "0.1.3"}}), "a 0.1.5, b 1.0.0");
    CHECK_EQUAL(e.select({}), "");
}

TEST(selection_with_shared_dependencies) {
    Example e({"a 1.0.0: c 1.1", "b 1.0.0: c 1.3", "c 1.1.0: d 1", "c 1.3.0:", "c 1.9.0:", "d 1.0.0:"});
    // `d` is needed only by c 1.1.0, which is not selected
    CHECK_EQUAL(e.select({{"a", "1"}, {"b", "1"}}), "a 1.0.0, b 1.0.0, c 1.3.0");
    CHECK_EQUAL(e.select({{"a", "1"}}), "a 1.0.0, c 1.1.0, d 1.0.0");
}

TEST(selection_conflicts) {
    Example e({"a 1.0.0: c 1", "b 1.0.0: c 2", "b 1.1.0: c 1", "c 1.0.0:", "c 2.0.0:"});
    CHECK_EQUAL(e.select({{"a", "1"}, {"b", "1"}}), "'a 1.0.0' needs 'c' 1.0.0, but 'b 1.0.0' needs 2.0.0");
    // b 1.0.0 is not selected, so it does not matter what it needs
    CHECK_EQUAL(e.select({{"a", "1"}, {"b", "1"}, {"b", "1.1"}}), "a 1.0.0, b 1.1.0, c 1.0.0");
    CHECK_EQUAL(e.select({{"c", "1"}, {"c", "2"}}), "'app' needs 'c' 1.0.0, but 'app' needs 2.0.0");
}

TEST(selection_of_missing_packages) {
    Example e({"a 0.1.0: x 1", "c 0.1.0:", "c 0.1.1 yanked:"});
    CHECK_EQUAL(e.select({{"a", "0.1"}}), "package 'x', needed by 'a 0.1.0', is not in the repository");
    CHECK_EQUAL(e.select({{"c", "0.1.1"}}),
                "no published version of 'c' satisfies 'app', which needs 0.1.1");
    CHECK_EQUAL(e.select({{"a", "0.1"}}, {}, false, "x"), "a 0.1.0");  // `x` is a local package
}

TEST(selection_with_yanked_versions) {
    Example e({"a 0.1.0 yanked:", "a 0.1.1:", "a 0.1.2:"});
    CHECK_EQUAL(e.select({{"a", "0.1"}}), "a 0.1.1");
    LockedVersions locked = {{"a", {{0, 1, 0}, Example::checksum("0.1.0")}}};
    CHECK_EQUAL(e.select({{"a", "0.1"}}, locked, true), "a 0.1.0");
    CHECK_EQUAL(e.select({{"a", "0.1"}}, locked, false), "a 0.1.0");
    CHECK_EQUAL(e.select({{"a", "0.1.1"}}, locked, false), "a 0.1.1");
}

TEST(selection_with_locked_versions) {
    Example e({"a 0.1.0:", "a 0.1.1:", "a 0.1.2:"});
    LockedVersions locked = {{"a", {{0, 1, 2}, Example::checksum("0.1.2")}}};
    CHECK_EQUAL(e.select({{"a", "0.1"}}, locked, true), "a 0.1.2");
    CHECK_EQUAL(e.select({{"a", "0.1"}}, locked, false), "a 0.1.0");
    locked["a"].checksum = Example::checksum("x");
    CHECK_EQUAL(e.select({{"a", "0.1"}}, locked, true),
                "'a' 0.1.2 in the repository is not the same as in cxx.lock");
    locked["a"].version = {0, 1, 7};
    CHECK_EQUAL(e.select({{"a", "0.1"}}, locked, true),
                "cxx.lock has 'a' 0.1.7, which is not in the repository");
}
