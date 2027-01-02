module cxx;

import core;
import algo;
import collections;
import fmt;
import fs;
import text;

namespace cxx {

bool Package::has(SourceKind kind) const {
    return algo::any(sources, [&](const Source& source) { return source.kind == kind; });
}

// Files called "name.macos.cpp" or "name.linux.cppm" are for one system only.
static bool is_for_other_system(Str file) {
    return text::ends_with(fs::stem(file), os::is_macos ? Str(".linux") : Str(".macos"));
}

Result<Vec<Source>> find_sources(Str directory) {
    String src = fs::join(directory, "src");
    Vec<Source> sources;
    if (fs::is_directory(src)) {
        auto files = os::list_files(src);
        if (!files)
            return files.error();
        for (Str file : *files) {
            if (is_for_other_system(file))
                continue;
            String path = fs::join("src", file);
            if (file == "lib.cppm")
                sources.push({SourceKind::library, core::move(path)});
            else if (file == "main.cpp")
                sources.push({SourceKind::program, core::move(path)});
            else if (text::ends_with(file, ".cppm"))
                sources.push({SourceKind::partition, core::move(path)});
            else if (text::ends_with(file, ".cpp"))
                sources.push({SourceKind::implementation, core::move(path)});
        }
    }

    auto has = [&](SourceKind kind) {
        return algo::any(sources, [&](const Source& source) { return source.kind == kind; });
    };
    if (has(SourceKind::library))
        return sources;
    if (!has(SourceKind::program))
        return Error("the package has no src/lib.cppm and no src/main.cpp", directory);
    for (const Source& source : sources)
        if (source.kind != SourceKind::program)
            return Error("this file needs a src/lib.cppm, which defines the module it belongs to",
                         fs::join(directory, source.path));
    return sources;
}

Result<String> find_package_root(Str directory) {
    for (Option<Str> current = directory; current; current = fs::parent(*current)) {
        if (fs::exists(fs::join(*current, "cxx.toml")))
            return String(*current);
        if (*current == ".")
            break;
    }
    return Error("there is no cxx.toml in this directory or above it", "", 0,
                 "'cxx new' creates a package");
}

static Result<void> use_example(Package& package, Str name) {
    String file = fmt::format("examples/{}.cpp", name);
    if (!text::contains(name, "/") && fs::exists(fs::join(package.directory, file))) {
        package.sources.push({SourceKind::example, core::move(file)});
        return {};
    }
    Vec<String> names;
    if (auto entries = os::list_directory(fs::join(package.directory, "examples")))
        for (const fs::Entry& entry : *entries)
            if (!text::starts_with(entry.name, "."))
                if (auto stem = text::strip_suffix(entry.name, ".cpp"))
                    names.emplace(*stem);
    return Error(fmt::format("the package has no example '{}'", name), package.directory, 0,
                 names.is_empty() ? String("examples are in examples/*.cpp")
                                  : text::concat("it has: ", text::join(names, ", ")));
}

static Result<void> use_all_examples(Package& package) {
    String examples = fs::join(package.directory, "examples");
    if (!fs::is_directory(examples))
        return {};
    auto entries = os::list_directory(examples);
    if (!entries)
        return entries.error();
    for (const fs::Entry& entry : *entries)
        if (!text::starts_with(entry.name, ".") && text::ends_with(entry.name, ".cpp") &&
            !is_for_other_system(entry.name))
            package.sources.push({SourceKind::example, fs::join("examples", entry.name)});
    return {};
}

Result<void> use_goal(Package& package, const Goal& goal) {
    if (goal.list)
        return {};
    if (goal.check) {
        if (auto r = use_all_examples(package); !r)
            return r;
    } else {
        package.sources.retain([](const Source& s) { return s.kind != SourceKind::program; });
        if (!goal.example.is_empty())
            return use_example(package, goal.example);
    }
    bool found = false;
    String tests = fs::join(package.directory, "tests");
    if (fs::is_directory(tests)) {
        auto files = os::list_files(tests);
        if (!files)
            return files.error();
        for (Str file : *files)
            if (text::ends_with(file, ".cpp") && !is_for_other_system(file)) {
                package.sources.push({SourceKind::test, fs::join("tests", file)});
                found = true;
            }
    }
    if (!found && goal.check)
        return {};
    if (!found)
        return Error("the package has no tests", package.directory, 0, "tests are in tests/*.cpp");
    if (package.manifest.name != "test" && !package.manifest.find_dependency("test", true))
        return Error("tests need the package 'test' in [dev-dependencies]", package.manifest.file);
    return {};
}

}  // namespace cxx
