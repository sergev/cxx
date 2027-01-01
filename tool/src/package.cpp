#include "package.hpp"

#include <algorithm>

#include "os.hpp"
#include "path.hpp"

bool Package::has(SourceKind kind) const {
    return std::ranges::any_of(sources, [=](const Source& source) { return source.kind == kind; });
}

// Files called "name.macos.cpp" or "name.linux.cppm" are for one system only.
static bool is_for_other_system(std::string_view file) {
    std::string_view stem = file.substr(0, file.rfind('.'));
    return stem.ends_with(os::is_macos ? ".linux" : ".macos");
}

Result<std::vector<Source>> find_sources(const std::string& dir) {
    std::string src = path::join(dir, "src");
    std::vector<Source> sources;
    if (os::is_directory(src)) {
        auto files = os::list_files(src);
        if (!files)
            return files.error();
        for (const auto& file : *files) {
            if (is_for_other_system(file))
                continue;
            std::string name = "src/" + file;
            if (file == "lib.cppm")
                sources.push_back({SourceKind::library, name});
            else if (file == "main.cpp")
                sources.push_back({SourceKind::program, name});
            else if (file.ends_with(".cppm"))
                sources.push_back({SourceKind::partition, name});
            else if (file.ends_with(".cpp"))
                sources.push_back({SourceKind::implementation, name});
        }
    }

    bool library = false, program = false;
    const Source* other = nullptr;
    for (const auto& source : sources) {
        if (source.kind == SourceKind::library)
            library = true;
        else if (source.kind == SourceKind::program)
            program = true;
        else if (!other)
            other = &source;
    }
    if (!library && !program)
        return Error{"the package has no src/lib.cppm and no src/main.cpp", dir};
    if (!library && other)
        return Error{"this file needs a src/lib.cppm, which defines the module it belongs to",
                     path::join(dir, other->path)};
    return sources;
}

Result<std::string> find_package_root(const std::string& dir) {
    for (std::string current = dir;; current = path::parent(current)) {
        if (os::exists(path::join(current, "cxx.toml")))
            return current;
        if (current == path::parent(current))
            return Error{"there is no cxx.toml in this directory or above it", "", 0,
                         "'cxx new' creates a package"};
    }
}

static Result<void> use_example(Package& package, const std::string& name) {
    const std::string file = "examples/" + name + ".cpp";
    if (name.find('/') == std::string::npos && os::exists(path::join(package.dir, file))) {
        package.sources.push_back({SourceKind::example, file});
        return {};
    }
    std::string names;
    if (auto entries = os::list_directory(path::join(package.dir, "examples")))
        for (const auto& entry : *entries)
            if (entry.name.ends_with(".cpp") && !entry.name.starts_with('.'))
                names += (names.empty() ? "" : ", ") + entry.name.substr(0, entry.name.size() - 4);
    return Error{"the package has no example '" + name + "'", package.dir, 0,
                 names.empty() ? "examples are in examples/*.cpp" : "it has: " + names};
}

Result<void> use_goal(Package& package, const Goal& goal) {
    std::erase_if(package.sources,
                  [](const Source& source) { return source.kind == SourceKind::program; });
    if (!goal.example.empty())
        return use_example(package, goal.example);
    bool found = false;
    std::string tests = path::join(package.dir, "tests");
    if (os::is_directory(tests)) {
        auto files = os::list_files(tests);
        if (!files)
            return files.error();
        for (const auto& file : *files)
            if (file.ends_with(".cpp") && !is_for_other_system(file)) {
                package.sources.push_back({SourceKind::test, "tests/" + file});
                found = true;
            }
    }
    if (!found)
        return Error{"the package has no tests", package.dir, 0, "tests are in tests/*.cpp"};
    for (const auto* list : {&package.manifest.dependencies, &package.manifest.dev_dependencies})
        for (const auto& dependency : *list)
            if (dependency.name == "test")
                return {};
    if (package.manifest.name == "test")
        return {};
    return Error{"tests need the package 'test' in [dev-dependencies]", package.manifest.file};
}
