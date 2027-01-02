module cxx;

import core;
import algo;
import collections;
import crypto;
import fmt;
import fs;
import regex;
import text;

namespace cxx {

// -DCXX_FEATURE_UNICODE=1 for the feature "unicode".
static String feature_flag(Str name) {
    String flag("-DCXX_FEATURE_");
    for (char c : name)
        flag.push(c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c);
    flag.append("=1");
    return flag;
}

static bool is_library(SourceKind kind) {
    return kind == SourceKind::library || kind == SourceKind::partition ||
           kind == SourceKind::implementation;
}

Vec<Unit> list_units(const Vec<Package>& packages) {
    Str root = packages.last()->directory;
    Vec<Unit> units;
    for (auto [i, package] : algo::enumerate(packages)) {
        // Messages of the compiler have these paths. From a project to ~/.cxx, a relative one would be
        // long, and in a template the compiler even puts the absolute path of the project before it.
        // The library files of a workspace member need the same path in every project.
        String relative = package.label.is_empty() ? fs::relative_path(root, package.directory)
                                                   : package.directory.clone();
        for (const Source& source : package.sources) {
            if (source.kind == SourceKind::program && i != packages.size() - 1)
                continue;
            Unit unit{.package = i, .kind = source.kind};
            bool is_shared = package.is_member && is_library(source.kind);
            Str directory = is_shared ? package.directory : relative;
            unit.path = directory == "." ? source.path.clone() : fs::join(directory, source.path);
            unit.shown = i == packages.size() - 1                ? source.path.clone()
                         : package.shown_name().is_empty() ? unit.path.clone()
                                                           : fs::join(package.shown_name(), source.path);
            for (Str name : package.features)
                if (name != "default")
                    unit.flags.push(feature_flag(name));
            units.push(core::move(unit));
        }
    }
    return units;
}

i32 find_line(Str text, Str keyword, Str name) {
    // `import a` must not match `a:b`, and `module;` declares nothing.
    const String rest = name.is_empty()
                            ? String("(?:[^;\\s]|$)")
                            : text::concat(regex::escape(name), "\\s*(?:[^\\w\\s:.]|$)");
    const auto declaration = *regex::Regex::compile(
        fmt::format("^\\s*(?:export\\b\\s*)?{}\\b\\s*{}", regex::escape(keyword), rest));
    for (auto [i, line] : algo::enumerate(text::lines(text)))
        if (declaration.is_match(line))
            return static_cast<i32>(i) + 1;
    return 0;
}

// Checks one file. `providers` has the files seen before it, by the module that they define.
static Result<void> check_unit(const Vec<Package>& packages, const Unit& unit,
                               const Set<Str>& all_modules, const Map<Str, const Unit*>& providers) {
    const Manifest& manifest = packages[unit.package].manifest;
    Str own = manifest.name, provides = unit.module.provides;

    auto error = [&](Str message, Str keyword, Str name, Str note = "") {
        String file = fs::join(packages.last()->directory, unit.path);
        auto bytes = os::read_bytes(file);
        i32 line = bytes ? find_line(String::from_utf8_lossy(*bytes), keyword, name) : 0;
        return Error(message, file, line, note);
    };

    switch (unit.kind) {
    case SourceKind::library:
        if (provides != own)
            return error(fmt::format("the library of package '{}' must be the module '{}'", own, own),
                         "module", "", fmt::format("the file must contain 'export module {};'", own));
        break;
    case SourceKind::partition:
        if (!text::starts_with(provides, text::concat(own, ":")))
            return error(fmt::format("this file must be a partition of the module '{}'", own),
                         "module", "",
                         fmt::format("the file must contain 'export module {}:<part>;'", own));
        break;
    case SourceKind::implementation:
        if (!provides.is_empty() || !algo::contains(unit.module.imports, own))
            return error(fmt::format("this file must belong to the module '{}'", own), "module", "",
                         provides.is_empty()
                             ? fmt::format("the file must contain 'module {};'", own)
                             : String("files that define a partition end in '.cppm'"));
        break;
    case SourceKind::program:
        if (!provides.is_empty())
            return error("src/main.cpp cannot define a module", "module", "");
        break;
    case SourceKind::test:
    case SourceKind::example:
        if (!provides.is_empty())
            return error("tests and examples cannot define a module", "module", "");
        break;
    }

    if (!provides.is_empty())
        if (auto other = providers.find(provides))
            return error(fmt::format("module '{}' is also defined in '{}'", provides, (*other)->path),
                         "module", provides);

    bool is_dev = unit.kind == SourceKind::test || unit.kind == SourceKind::example;
    for (Str name : unit.module.imports) {
        auto colon = text::position_of(name, ":");
        Str package = name.slice(0, colon.value_or(name.size()));
        Str part = name.slice_from(package.size());
        if (package == own) {
            if (!all_modules.contains(name))
                return error(part.is_empty()
                                 ? String("this package has no library to import")
                                 : fmt::format("module '{}' has no partition '{}'", own, part),
                             "import", part.is_empty() ? name : part);
        } else if (!manifest.find_dependency(package, is_dev)) {
            return error(fmt::format("module '{}' is imported, but is not in [{}]", package,
                                     is_dev ? Str("dev-dependencies") : Str("dependencies")),
                         "import", package,
                         fmt::format("add '{}' to '{}'", package, manifest.file));
        }
    }
    return {};
}

Result<void> check_modules(const Vec<Package>& packages, const Vec<Unit>& units) {
    Set<Str> all_modules;
    for (const Unit& unit : units)
        all_modules.insert(unit.module.provides);
    Map<Str, const Unit*> providers;
    for (const Unit& unit : units) {
        if (auto r = check_unit(packages, unit, all_modules, providers); !r)
            return r;
        providers.insert(unit.module.provides, &unit);
    }
    return {};
}

class Sorter {
public:
    explicit Sorter(Vec<Unit>& units) : units_(units), positions_(Vec<usize>::filled(units.size(), none)) {
        for (auto [i, unit] : algo::enumerate(units))
            if (!unit.module.provides.is_empty())
                providers_.insert(unit.module.provides.clone(), i);
    }
    Vec<usize> order{};  // indexes of the files
    // The files that are being visited. After a cycle it ends with a file that it contains twice.
    Vec<usize> active{};

    // Adds a file after everything it imports. Returns false if there is a cycle.
    bool visit(usize index) {
        if (positions_[index] != none)
            return true;
        bool is_cycle = algo::contains(active, index);
        active.push(index);
        if (is_cycle)
            return false;
        Unit& unit = units_[index];
        for (Str name : unit.module.imports)
            if (auto provider = providers_.find(name)) {
                if (!visit(*provider))
                    return false;
                unit.dependencies.push(positions_[*provider]);
            }
        (void)active.pop();
        positions_[index] = order.size();
        order.push(index);
        return true;
    }

private:
    static constexpr usize none = core::max_of<usize>;
    Vec<Unit>& units_;
    Map<String, usize> providers_{};
    Vec<usize> positions_;  // in `order`
};

Result<Vec<Unit>> sort_units(Vec<Unit> units, Str directory) {
    Sorter sorter(units);
    for (usize i = 0; i < units.size(); i++) {
        if (sorter.visit(i))
            continue;
        usize last = *sorter.active.last();
        auto cycle = algo::skip(sorter.active, *algo::position_of(sorter.active, last));
        String chain = text::join(
            algo::map(cycle, [&](usize index) -> Str { return units[index].module.provides; }), " -> ");
        return Error(text::concat("modules import each other: ", chain),
                     fs::join(directory, units[last].path));
    }
    Vec<Unit> sorted;
    for (usize index : sorter.order)
        sorted.push(core::move(units[index]));
    return sorted;
}

void set_path_flags(const Vec<Package>& packages, Vec<Unit>& units) {
    // The last option that matches wins, so that a package inside another one must come later.
    auto order = algo::collect<Vec<usize>>(algo::numbers(packages.size()));
    algo::sort_by_key(order, [&](usize i) -> Str { return packages[i].directory; });
    auto add_names = [&](Vec<String>& flags, auto is_needed) {
        for (usize i : order)
            if (Str name = packages[i].shown_name(); !name.is_empty() && is_needed(i))
                flags.push(fmt::format("-fmacro-prefix-map={}/={}/", packages[i].directory, name));
    };
    // In a template the places come from a compiled module, and then the compiler makes them
    // absolute. So every file needs the flags for all packages.
    Vec<String> general;
    general.push(fmt::format("-fmacro-prefix-map={}/=", packages.last()->directory));
    add_names(general, [](usize) { return true; });

    Vec<Vec<bool>> used;  // the packages that each file needs
    for (Unit& unit : units) {
        auto needed = Vec<bool>::filled(packages.size(), false);
        needed[unit.package] = true;
        unit.is_portable = packages[unit.package].is_member && is_library(unit.kind);
        for (usize dependency : unit.dependencies) {
            unit.is_portable &= units[dependency].is_portable;
            for (usize i = 0; i < packages.size(); i++)
                needed[i] |= used[dependency][i];
        }
        if (unit.is_portable) {
            // Nothing here may depend on the project. The compiler would write down where it runs.
            unit.path_flags.push(String("-fdebug-compilation-dir=/"));
            add_names(unit.path_flags, [&](usize i) { return needed[i]; });
        } else {
            unit.path_flags = general.clone();
        }
        used.push(core::move(needed));
    }
}

void name_results(const Vec<Package>& packages, Vec<Unit>& units, Str compiler) {
    Vec<String> keys;
    for (Unit& unit : units) {
        // The path is part of the result too: in messages and in debug information.
        crypto::Hasher hasher;
        hasher.add(compiler).add("\n").add(unit.path).add("\n").add(unit.hash);
        for (Str flag : unit.path_flags)
            hasher.add("\n").add(flag);
        for (usize dependency : unit.dependencies)
            hasher.add("\n").add(keys[dependency]);
        keys.push(hex_of(hasher.finish()));
        unit.result = fmt::format("{}/{}-{}", packages[unit.package].manifest.name,
                                  fs::stem(unit.path), keys.last()->slice(0, 16));
    }
}

}  // namespace cxx
