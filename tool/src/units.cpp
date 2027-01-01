#include "units.hpp"

#include "os.hpp"
#include "path.hpp"
#include "sha256.hpp"

std::vector<Unit> list_units(const std::vector<Package>& packages) {
    const std::string& root = packages.back().dir;
    std::vector<Unit> units;
    for (std::size_t i = 0; i < packages.size(); i++) {
        const std::string dir = path::relative(root, packages[i].dir);
        const std::string& label = packages[i].label;
        for (const auto& source : packages[i].sources) {
            if (source.kind == SourceKind::program && i != packages.size() - 1)
                continue;
            Unit unit{i, source.kind, path::join(dir, source.path)};
            unit.shown = label.empty() ? unit.path : label + "/" + source.path;
            for (std::string name : packages[i].features) {
                if (name == "default")
                    continue;
                for (char& c : name)
                    c = c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
                unit.flags.push_back("-DCXX_FEATURE_" + name + "=1");
            }
            units.push_back(std::move(unit));
        }
    }
    return units;
}

static std::string_view skip_spaces(std::string_view text) {
    while (text.starts_with(' ') || text.starts_with('\t'))
        text.remove_prefix(1);
    return text;
}

// Removes a whole word and the spaces after it from the start of `line`.
static bool skip_word(std::string_view& line, std::string_view word) {
    if (!line.starts_with(word))
        return false;
    std::string_view rest = line.substr(word.size());
    if (!rest.empty()) {
        char c = rest[0];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')
            return false;
    }
    line = skip_spaces(rest);
    return true;
}

int find_line(std::string_view text, std::string_view keyword, std::string_view name) {
    int number = 1;
    while (!text.empty()) {
        auto end = text.find('\n');
        std::string_view line = skip_spaces(text.substr(0, end));
        skip_word(line, "export");
        if (skip_word(line, keyword)) {
            // `import a` must not match `a:b`, and `module;` declares nothing.
            bool found = name.empty() ? !line.starts_with(';')
                                      : skip_word(line, name) && !line.starts_with(':') &&
                                            !line.starts_with('.');
            if (found)
                return number;
        }
        if (end == text.npos)
            break;
        text.remove_prefix(end + 1);
        number++;
    }
    return 0;
}

Result<void> check_modules(const std::vector<Package>& packages, const std::vector<Unit>& units) {
    auto provided = [&](const std::string& name) {
        for (const auto& unit : units)
            if (unit.module.provides == name)
                return true;
        return false;
    };

    for (std::size_t index = 0; index < units.size(); index++) {
        const Unit& unit = units[index];
        const Manifest& manifest = packages[unit.package].manifest;
        const std::string& own = manifest.name;
        const std::string& provides = unit.module.provides;
        const std::string file = path::join(packages.back().dir, unit.path);

        auto error = [&](const std::string& message, std::string_view keyword,
                         std::string_view name, const std::string& note = "") {
            auto text = os::read_file(file);
            return Error{message, file, text ? find_line(*text, keyword, name) : 0, note};
        };

        switch (unit.kind) {
        case SourceKind::library:
            if (provides != own)
                return error("the library of package '" + own + "' must be the module '" + own + "'",
                             "module", "", "the file must contain 'export module " + own + ";'");
            break;
        case SourceKind::partition:
            if (!provides.starts_with(own + ":"))
                return error("this file must be a partition of the module '" + own + "'", "module",
                             "", "the file must contain 'export module " + own + ":<part>;'");
            break;
        case SourceKind::implementation: {
            bool belongs = false;
            for (const auto& name : unit.module.imports)
                belongs |= name == own;
            if (!provides.empty() || !belongs)
                return error("this file must belong to the module '" + own + "'", "module", "",
                             provides.empty() ? "the file must contain 'module " + own + ";'"
                                              : "files that define a partition end in '.cppm'");
            break;
        }
        case SourceKind::program:
            if (!provides.empty())
                return error("src/main.cpp cannot define a module", "module", "");
            break;
        case SourceKind::test:
        case SourceKind::example:
            if (!provides.empty())
                return error("tests and examples cannot define a module", "module", "");
            break;
        }

        if (!provides.empty())
            for (std::size_t i = 0; i < index; i++)
                if (units[i].module.provides == provides)
                    return error("module '" + provides + "' is also defined in '" + units[i].path +
                                     "'",
                                 "module", provides);

        for (const auto& name : unit.module.imports) {
            std::string package = name.substr(0, name.find(':'));
            std::string part = package == name ? "" : name.substr(package.size());
            if (package == own) {
                if (!provided(name))
                    return error(part.empty() ? "this package has no library to import"
                                              : "module '" + own + "' has no partition '" + part + "'",
                                 "import", part.empty() ? name : part);
            } else if (bool is_test = unit.kind == SourceKind::test ||
                                      unit.kind == SourceKind::example;
                       !manifest.find_dependency(package, is_test)) {
                return error("module '" + package + "' is imported, but is not in [" +
                                 (is_test ? "dev-dependencies]" : "dependencies]"),
                             "import", package,
                             "add '" + package + "' to '" + manifest.file + "'");
            }
        }
    }
    return {};
}

namespace {

class Sorter {
public:
    explicit Sorter(const std::vector<Unit>& units) : units_(units), position_(units.size(), none) {}
    std::vector<Unit> sorted;

    // Adds a file after everything it imports. Returns false if there is a cycle; then
    // `active` ends with it.
    bool visit(std::size_t index) {
        if (position_[index] != none)
            return true;
        for (std::size_t i : active)
            if (i == index) {
                active.push_back(index);
                return false;
            }
        active.push_back(index);
        Unit unit = units_[index];
        for (const auto& name : unit.module.imports)
            for (std::size_t i = 0; i < units_.size(); i++)
                if (units_[i].module.provides == name) {
                    if (!visit(i))
                        return false;
                    unit.dependencies.push_back(position_[i]);
                }
        active.pop_back();
        position_[index] = sorted.size();
        sorted.push_back(std::move(unit));
        return true;
    }

    std::vector<std::size_t> active;

private:
    static constexpr std::size_t none = -1;
    const std::vector<Unit>& units_;
    std::vector<std::size_t> position_;  // in `sorted`
};

}  // namespace

Result<std::vector<Unit>> sort_units(const std::vector<Unit>& units, const std::string& dir) {
    Sorter sorter(units);
    for (std::size_t i = 0; i < units.size(); i++) {
        if (sorter.visit(i))
            continue;
        std::size_t last = sorter.active.back(), start = 0;
        while (sorter.active[start] != last)
            start++;
        std::string chain;
        for (; start < sorter.active.size(); start++)
            chain += (chain.empty() ? "" : " -> ") + units[sorter.active[start]].module.provides;
        return Error{"modules import each other: " + chain, path::join(dir, units[last].path)};
    }
    return std::move(sorter.sorted);
}

void name_results(const std::vector<Package>& packages, std::vector<Unit>& units,
                  const std::string& compiler) {
    std::vector<std::string> keys;
    for (auto& unit : units) {
        // The path is part of the result too: in messages and in debug information.
        std::string text = compiler + "\n" + unit.path + "\n" + unit.hash;
        for (auto dependency : unit.dependencies)
            text += "\n" + keys[dependency];
        keys.push_back(sha256(text));

        std::string name = path::filename(unit.path);
        unit.result = packages[unit.package].manifest.name + "/" + name.substr(0, name.rfind('.')) +
                      "-" + keys.back().substr(0, 16);
    }
}
