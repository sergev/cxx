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

namespace {

class Graph {
public:
    std::vector<Package> packages;

    // `from` is the dependency that leads to this package, null for the first one.
    Result<void> visit(const std::string& dir, const Dependency* from, const std::string& from_file) {
        auto blame = [&](const std::string& message, const std::string& note = "") {
            return Error{message, from_file, from ? from->line : 0, note};
        };

        for (std::size_t i = 0; i < active_.size(); i++) {
            if (active_[i].dir != dir)
                continue;
            std::string chain;
            for (; i < active_.size(); i++)
                chain += active_[i].name + " -> ";
            return blame("packages depend on each other: " + chain + from->name);
        }
        auto check_name = [&](const std::string& name) -> Result<void> {
            if (!from || from->name == name)
                return {};
            return blame("dependency '" + from->name + "' is a package called '" + name + "'",
                         "both names must be the same");
        };
        for (const auto& package : packages)
            if (package.dir == dir)
                return check_name(package.manifest.name);

        std::string file = path::join(dir, "cxx.toml");
        if (from && !os::exists(file))
            return blame("dependency '" + from->name + "' has no cxx.toml in '" + dir + "'");
        auto text = os::read_file(file);
        if (!text)
            return text.error();
        auto manifest = parse_manifest(*text, file);
        if (!manifest)
            return manifest.error();
        if (!manifest->unsupported.empty())
            return Error{manifest->unsupported + " is not supported yet", file,
                         manifest->unsupported_line};

        Package package{dir, *manifest, {}};
        if (auto r = check_name(package.manifest.name); !r)
            return r;
        for (const auto& other : packages)
            if (other.manifest.name == package.manifest.name)
                return same_name(package, other.dir, blame);
        for (const auto& other : active_)
            if (other.name == package.manifest.name)
                return same_name(package, other.dir, blame);

        auto sources = find_sources(dir);
        if (!sources)
            return sources.error();
        package.sources = *sources;
        if (from && !package.has(SourceKind::library))
            return blame("dependency '" + from->name + "' is not a library",
                         "a library has the file src/lib.cppm");

        active_.push_back({dir, package.manifest.name});
        for (const auto& dependency : package.manifest.dependencies) {
            if (dependency.path.empty())
                return Error{"dependency '" + dependency.name + "' is not a local directory", file,
                             dependency.line,
                             "only dependencies with 'path' are supported in this version"};
            auto target = os::real_path(path::join(dir, dependency.path));
            if (!target)
                return Error{"dependency '" + dependency.name + "': " + target.error().message,
                             file, dependency.line};
            if (auto r = visit(*target, &dependency, file); !r)
                return r;
        }
        active_.pop_back();
        packages.push_back(std::move(package));
        return {};
    }

private:
    struct Active {
        std::string dir, name;
    };
    std::vector<Active> active_;  // the packages whose dependencies are being loaded

    template <class Blame>
    static Result<void> same_name(const Package& package, const std::string& other, Blame blame) {
        return blame("two different packages are called '" + package.manifest.name + "'",
                     "they are in '" + other + "' and '" + package.dir + "'");
    }
};

}  // namespace

Result<std::vector<Package>> load_packages(const std::string& dir) {
    Graph graph;
    if (auto r = graph.visit(dir, nullptr, ""); !r)
        return r.error();
    return std::move(graph.packages);
}
