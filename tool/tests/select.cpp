import core;
import cxx;
import fmt;
import fs;
import test;
import text;

using namespace cxx;

namespace {

// A repository that has only an index. "a 0.1.0: b 0.1, c 1" is a version with dependencies;
// "a 0.1.0 yanked:" one that is yanked.
class Example {
public:
    explicit Example(std::initializer_list<Str> versions) {
        for (Str text : versions) {
            auto [title, dependencies] = *text::split_once(text, ":");
            auto [name, rest] = *text::split_once(title, " ");
            Str version = text::strip_suffix(rest, " yanked").value_or(rest);
            String list;
            if (Str all = text::trim(dependencies); !all.is_empty())
                for (Str dependency : text::split(all, ", ")) {
                    auto [other, minimum] = *text::split_once(dependency, " ");
                    fmt::append(list, "{}{} = \"{}\"", list.is_empty() ? Str() : Str(", "), other, minimum);
                }
            fmt::append(index_.find_or_insert(String(name)),
                        "[[version]]\nversion = \"{}\"\nchecksum = \"{}\"\nyanked = {}\n"
                        "dependencies = {{ {} }}\n",
                        version, checksum(version), version.size() != rest.size(), list);
        }
        *fs::make_directory(directory_.join("index"));
        for (auto [name, text] : index_)
            *fs::write_text(directory_.join(fmt::format("index/{}.toml", name)), text);
    }

    static String checksum(Str version) {
        String result = text::concat("sha256:", version);
        while (result.size() < 7 + 64)
            result.push('0');
        return result;
    }

    // The selected versions as "a 0.1.0, b 0.2.0", or the error.
    String select(std::initializer_list<Str[2]> requirements, const LockedVersions& locked = {},
                  bool keep = false, Str local = "") {
        Repository repository(directory_.path());
        Selector selector(repository, locked, keep);
        for (auto& [name, version] : requirements)
            selector.add({.name = String(name), .minimum = *parse_version(version, 1), .by = String("app")});
        auto result = selector.run([&](const Requirement& r) -> Result<bool> { return r.name == local; });
        if (!result)
            return result.error().message.clone();
        Vec<String> names;
        for (const Selected& selected : *result)
            names.push(fmt::format("{} {}", selected.name, selected.entry->version));
        return text::join(names, ", ");
    }

private:
    Map<String, String> index_;
    fs::TemporaryDirectory directory_ = *fs::TemporaryDirectory::create();
};

LockedVersions locked_a(Version version, Str checksum) {
    LockedVersions result;
    result.insert(String("a"), {version, Example::checksum(checksum)});
    return result;
}

}  // namespace

static test::Case lowest{"selection takes the lowest that works", [] {
    Example e({"a 0.1.0:", "a 0.1.1:", "a 0.1.5:", "a 0.2.0:", "b 1.0.0: a 0.1.1", "b 1.4.0: a 0.1.5"});
    test::equal(e.select({{"a", "0.1"}}), "a 0.1.0");
    test::equal(e.select({{"a", "0.1.2"}}), "a 0.1.5");  // 0.1.2 does not exist
    test::equal(e.select({{"a", "0.1"}, {"b", "1"}}), "a 0.1.1, b 1.0.0");
    test::equal(e.select({{"b", "1"}, {"a", "0.1.3"}}), "a 0.1.5, b 1.0.0");
    test::equal(e.select({}), "");
}};

static test::Case shared{"selection with shared dependencies", [] {
    Example e({"a 1.0.0: c 1.1", "b 1.0.0: c 1.3", "c 1.1.0: d 1", "c 1.3.0:", "c 1.9.0:", "d 1.0.0:"});
    // `d` is needed only by c 1.1.0, which is not selected
    test::equal(e.select({{"a", "1"}, {"b", "1"}}), "a 1.0.0, b 1.0.0, c 1.3.0");
    test::equal(e.select({{"a", "1"}}), "a 1.0.0, c 1.1.0, d 1.0.0");
}};

static test::Case conflicts{"selection with conflicts", [] {
    Example e({"a 1.0.0: c 1", "b 1.0.0: c 2", "b 1.1.0: c 1", "c 1.0.0:", "c 2.0.0:"});
    test::equal(e.select({{"a", "1"}, {"b", "1"}}), "'a 1.0.0' needs 'c' 1.0.0, but 'b 1.0.0' needs 2.0.0");
    // b 1.0.0 is not selected, so it does not matter what it needs
    test::equal(e.select({{"a", "1"}, {"b", "1"}, {"b", "1.1"}}), "a 1.0.0, b 1.1.0, c 1.0.0");
    test::equal(e.select({{"c", "1"}, {"c", "2"}}), "'app' needs 'c' 1.0.0, but 'app' needs 2.0.0");
}};

static test::Case missing{"selection of missing packages", [] {
    Example e({"a 0.1.0: x 1", "c 0.1.0:", "c 0.1.1 yanked:"});
    test::equal(e.select({{"a", "0.1"}}), "package 'x', needed by 'a 0.1.0', is not in the repository");
    test::equal(e.select({{"c", "0.1.1"}}), "no published version of 'c' satisfies 'app', which needs 0.1.1");
    test::equal(e.select({{"a", "0.1"}}, {}, false, "x"), "a 0.1.0");  // `x` is a local package
}};

static test::Case yanked{"selection with yanked versions", [] {
    Example e({"a 0.1.0 yanked:", "a 0.1.1:", "a 0.1.2:"});
    test::equal(e.select({{"a", "0.1"}}), "a 0.1.1");
    auto locked = locked_a({0, 1, 0}, "0.1.0");
    test::equal(e.select({{"a", "0.1"}}, locked, true), "a 0.1.0");
    test::equal(e.select({{"a", "0.1"}}, locked, false), "a 0.1.0");
    test::equal(e.select({{"a", "0.1.1"}}, locked, false), "a 0.1.1");
}};

static test::Case locked{"selection with locked versions", [] {
    Example e({"a 0.1.0:", "a 0.1.1:", "a 0.1.2:"});
    test::equal(e.select({{"a", "0.1"}}, locked_a({0, 1, 2}, "0.1.2"), true), "a 0.1.2");
    test::equal(e.select({{"a", "0.1"}}, locked_a({0, 1, 2}, "0.1.2"), false), "a 0.1.0");
    test::equal(e.select({{"a", "0.1"}}, locked_a({0, 1, 2}, "x"), true),
                "'a' 0.1.2 in the repository is not the same as in cxx.lock");
    test::equal(e.select({{"a", "0.1"}}, locked_a({0, 1, 7}, "x"), true),
                "cxx.lock has 'a' 0.1.7, which is not in the repository");
}};
