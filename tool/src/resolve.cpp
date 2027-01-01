// Finds all packages of a build: local ones, those from Git, and published ones.
#include <algorithm>
#include <deque>
#include <map>
#include <set>

#include "fetch.hpp"
#include "lock.hpp"
#include "os.hpp"
#include "package.hpp"
#include "path.hpp"
#include "repository.hpp"
#include "select.hpp"
#include "workspace.hpp"

namespace {

class Resolver {
public:
    Resolver(const std::string& root, const std::string& home, const std::string& repository)
        : root_(root), home_(home), repository_(repository) {}

    Result<std::vector<Package>> run(bool for_tests) {
        if (auto r = read_lock(); !r)
            return r.error();
        auto members = find_workspace_members(root_);
        if (!members)
            return members.error();
        members_ = *members;

        if (auto r = add_local({.dir = root_}); !r)
            return r.error();
        root_name_ = locals_.begin()->first;
        if (auto r = load_waiting(); !r)
            return r.error();
        if (auto r = select(); !r)
            return r.error();
        if (auto r = write_lock(); !r)
            return r.error();
        return collect(for_tests);
    }

private:
    // A package directory that has to be loaded, and the dependency that leads to it.
    struct Waiting {
        std::string dir;
        std::string name{};  // what the dependency calls it; "" for the main package
        std::string file{};  // the manifest with the dependency
        int line = 0;
        std::string label{};
    };

    std::string root_, root_name_, home_;
    Repository repository_;
    Lock lock_;              // as it was read
    bool has_lock_ = false;
    std::map<std::string, std::string> members_;
    bool uses_members_ = false;

    std::map<std::string, Package> locals_;  // also those from Git
    std::deque<Waiting> waiting_;
    std::vector<Requirement> requirements_;  // of local packages, for published ones
    std::vector<LockedPackage> from_git_;
    std::map<std::string, IndexEntry> selected_;

    std::string lock_file() const { return path::join(root_, "cxx.lock"); }

    Result<void> read_lock() {
        if (!os::exists(lock_file()))
            return {};
        auto text = os::read_file(lock_file());
        if (!text)
            return text.error();
        auto lock = parse_lock(*text, lock_file());
        if (!lock)
            return lock.error();
        lock_ = *lock;
        has_lock_ = true;
        return {};
    }

    Result<void> load_waiting() {
        while (!waiting_.empty()) {
            Waiting next = waiting_.front();
            waiting_.pop_front();
            if (auto r = add_local(next); !r)
                return r;
        }
        return {};
    }

    // Loads the manifest of a local package and looks at its dependencies.
    Result<void> add_local(const Waiting& from) {
        auto blame = [&](const std::string& message, const std::string& note = "") {
            return Error{message, from.file, from.line, note};
        };
        const std::string file = path::join(from.dir, "cxx.toml");
        if (!from.name.empty() && !os::exists(file))
            return blame("dependency '" + from.name + "' has no cxx.toml in '" + from.dir + "'");
        auto text = os::read_file(file);
        if (!text)
            return text.error();
        auto manifest = parse_manifest(*text, file);
        if (!manifest)
            return manifest.error();
        if (!from.name.empty() && manifest->name != from.name)
            return blame("dependency '" + from.name + "' is a package called '" + manifest->name +
                             "'",
                         "both names must be the same");
        if (auto other = locals_.find(manifest->name); other != locals_.end()) {
            if (other->second.dir == from.dir)
                return {};
            return blame("two different packages are called '" + manifest->name + "'",
                         "they are in '" + other->second.dir + "' and '" + from.dir + "'");
        }
        if (!manifest->unsupported.empty())
            return Error{manifest->unsupported + " is not supported yet", file,
                         manifest->unsupported_line};

        bool is_root = from.dir == root_;
        for (const auto* list : {&manifest->dependencies, &manifest->macos_dependencies,
                                 &manifest->linux_dependencies, &manifest->dev_dependencies}) {
            if (list == &manifest->dev_dependencies && !is_root)
                continue;
            for (const auto& dependency : *list)
                if (auto r = add_dependency(dependency, *manifest, from.dir); !r)
                    return r;
        }
        locals_.insert({manifest->name, Package{from.dir, *manifest, {}, from.label}});
        return {};
    }

    Result<void> add_dependency(const Dependency& dependency, const Manifest& manifest,
                                const std::string& dir) {
        if (!dependency.version.empty()) {
            requirements_.push_back({dependency.name, *parse_version(dependency.version, 1),
                                     manifest.name, manifest.file, dependency.line});
            return {};
        }
        if (!dependency.path.empty()) {
            auto target = os::real_path(path::join(dir, dependency.path));
            if (!target)
                return Error{"dependency '" + dependency.name + "': " + target.error().message,
                             manifest.file, dependency.line};
            waiting_.push_back({*target, dependency.name, manifest.file, dependency.line});
            return {};
        }

        std::string commit;
        for (const auto& locked : lock_.packages)
            if (locked.name == dependency.name && locked.git == dependency.git &&
                locked.tag == dependency.tag)
                commit = locked.commit;
        auto checkout = fetch_git(home_, dependency.name, dependency.git, dependency.tag, commit);
        if (!checkout)
            return Error{checkout.error().message, manifest.file, dependency.line,
                         checkout.error().note};
        waiting_.push_back({checkout->dir, dependency.name, manifest.file, dependency.line,
                            dependency.name + "-" + dependency.tag});
        if (std::ranges::find(from_git_, dependency.name, &LockedPackage::name) == from_git_.end())
            from_git_.push_back({.name = dependency.name,
                                 .git = dependency.git,
                                 .tag = dependency.tag,
                                 .commit = checkout->commit});
        return {};
    }

    // Whether a local package satisfies the requirement. Loads it if it is a workspace member.
    Result<bool> is_local(const Requirement& requirement) {
        auto local = locals_.find(requirement.name);
        if (local == locals_.end()) {
            auto member = members_.find(requirement.name);
            if (member == members_.end())
                return false;
            waiting_.push_back({member->second, requirement.name, requirement.file, requirement.line});
            if (auto r = load_waiting(); !r)
                return r.error();
            local = locals_.find(requirement.name);
        }
        uses_members_ |= members_.contains(requirement.name) && requirement.name != root_name_;
        Version version = *parse_version(local->second.manifest.version, 3);
        if (!accepts(requirement.minimum, version))
            return Error{"'" + requirement.by + "' needs '" + requirement.name + "' " +
                             requirement.minimum.text() + ", but the local package has version " +
                             version.text(),
                         requirement.file, requirement.line,
                         "the local package is in '" + local->second.dir + "'"};
        return true;
    }

    Result<void> select() {
        LockedVersions locked;
        for (const auto& package : lock_.packages)
            if (package.git.empty())
                locked[package.name] = {package.version, package.checksum};

        auto select_once = [&](bool keep) -> Result<std::vector<Selected>> {
            Selector selector(repository_, locked, keep);
            // The list grows while workspace members are loaded.
            std::size_t added = 0;
            auto add_new = [&] {
                while (added < requirements_.size())
                    selector.add(requirements_[added++]);
            };
            add_new();
            return selector.run([&](const Requirement& requirement) {
                auto result = is_local(requirement);
                add_new();
                return result;
            });
        };
        auto result = select_once(true);
        // The locked versions count only as long as the manifests ask for the same.
        if (has_lock_ && lock_.requirements != requirement_texts())
            result = select_once(false);
        if (!result)
            return result.error();
        for (const auto& selected : *result)
            selected_[selected.name] = selected.entry;
        return {};
    }

    // The requirements that local packages do not satisfy, for cxx.lock.
    std::vector<std::string> requirement_texts() const {
        std::set<std::string> texts;
        for (const auto& requirement : requirements_)
            if (!locals_.contains(requirement.name))
                texts.insert(requirement.name + " " + requirement.minimum.text());
        return {texts.begin(), texts.end()};
    }

    Result<void> write_lock() {
        if (uses_members_)
            return {};
        Lock lock{requirement_texts(), from_git_};
        for (auto& package : lock.packages)
            package.version = *parse_version(locals_.at(package.name).manifest.version, 3);
        for (const auto& [name, entry] : selected_)
            lock.packages.push_back(
                {.name = name, .version = entry.version, .checksum = entry.checksum});
        std::ranges::sort(lock.packages, {}, &LockedPackage::name);
        if (lock.packages.empty() && !has_lock_)
            return {};
        std::string text = format_lock(lock);
        if (has_lock_ && format_lock(lock_) == text)
            return {};
        return os::write_file(lock_file(), text);
    }

    // The packages that this build needs, each after its dependencies.
    Result<std::vector<Package>> collect(bool for_tests) {
        std::vector<Package> result;
        const Package& root = locals_.at(root_name_);
        if (auto r = add_to(result, root_name_, nullptr, ""); !r)
            return r.error();
        if (for_tests) {
            // The package itself is complete now, so its tests may use packages that need it.
            Package package = result.back();
            if (auto r = use_tests(package); !r)
                return r.error();
            for (const auto& dependency : root.manifest.dev_dependencies)
                if (auto r = add_to(result, dependency.name, &dependency, root.manifest.file); !r)
                    return r.error();
            std::erase_if(result, [&](const Package& other) { return other.dir == root_; });
            result.push_back(std::move(package));
        }
        return result;
    }

    std::vector<std::string> active_;  // the packages whose dependencies are being added

    Result<void> add_to(std::vector<Package>& result, const std::string& name,
                        const Dependency* from, const std::string& file) {
        auto blame = [&](const std::string& message, const std::string& note = "") {
            return Error{message, file, from ? from->line : 0, note};
        };
        if (auto start = std::ranges::find(active_, name); start != active_.end()) {
            std::string chain;
            for (; start != active_.end(); ++start)
                chain += *start + " -> ";
            return blame("packages depend on each other: " + chain + name);
        }
        for (const auto& package : result)
            if (package.manifest.name == name)
                return {};

        Package package;
        if (auto local = locals_.find(name); local != locals_.end()) {
            package = local->second;
        } else {
            auto loaded = load_published(name);
            if (!loaded)
                return loaded.error();
            package = *loaded;
        }
        auto sources = find_sources(package.dir);
        if (!sources)
            return sources.error();
        package.sources = *sources;
        if (from && !package.has(SourceKind::library))
            return blame("dependency '" + name + "' is not a library",
                         "a library has the file src/lib.cppm");

        active_.push_back(name);
        for (const auto& dependency : package.manifest.active_dependencies())
            if (auto r = add_to(result, dependency.name, &dependency, package.manifest.file); !r)
                return r;
        active_.pop_back();
        result.push_back(std::move(package));
        return {};
    }

    Result<Package> load_published(const std::string& name) {
        auto selected = selected_.find(name);
        if (selected == selected_.end())
            return Error{"the index of the repository does not mention '" + name +
                         "', which another package needs"};
        const IndexEntry& entry = selected->second;
        auto dir = fetch_package(home_, repository_, name, entry);
        if (!dir)
            return dir.error();
        const std::string file = path::join(*dir, "cxx.toml");
        auto text = os::read_file(file);
        if (!text)
            return text.error();
        auto manifest = parse_manifest(*text, file);
        if (!manifest)
            return manifest.error();
        if (manifest->name != name || manifest->version != entry.version.text())
            return Error{"this is not '" + name + "' " + entry.version.text() +
                             ", as the index of the repository says",
                         file};
        if (!manifest->unsupported.empty())
            return Error{manifest->unsupported + " is not supported yet", file,
                         manifest->unsupported_line};
        return Package{*dir, *manifest, {}, name + "-" + manifest->version};
    }
};

}  // namespace

// Enables a feature and those that it enables. Returns false if there is no such feature.
static bool enable(Package& package, const std::string& name) {
    const Feature* feature = package.manifest.find_feature(name);
    if (!feature)
        return false;
    if (std::ranges::find(package.features, name) != package.features.end())
        return true;
    package.features.push_back(name);
    for (const auto& other : feature->enables)
        enable(package, other);
    return true;
}

// A feature that any package asks for is enabled for all of them, since there is only one copy
// of each package in a build.
static Result<void> enable_features(std::vector<Package>& packages, bool for_tests,
                                    const std::vector<std::string>& features) {
    for (const auto& name : features)
        if (!enable(packages.back(), name))
            return Error{"the package has no feature '" + name + "'", packages.back().manifest.file};
    for (auto& package : packages)
        enable(package, "default");
    for (const auto& package : packages) {
        auto dependencies = package.manifest.active_dependencies();
        if (for_tests && &package == &packages.back())
            dependencies.insert(dependencies.end(), package.manifest.dev_dependencies.begin(),
                                package.manifest.dev_dependencies.end());
        for (const auto& dependency : dependencies)
            for (auto& other : packages)
                if (other.manifest.name == dependency.name)
                    for (const auto& name : dependency.features)
                        if (!enable(other, name))
                            return Error{"package '" + dependency.name + "' has no feature '" +
                                             name + "'",
                                         package.manifest.file, dependency.line};
    }
    for (auto& package : packages)
        std::ranges::sort(package.features);
    return {};
}

Result<std::vector<Package>> load_packages(const std::string& dir, bool for_tests,
                                           const std::vector<std::string>& features) {
    auto home = home_directory();
    if (!home)
        return home.error();
    auto repository = repository_directory(*home);
    if (!repository)
        return repository.error();
    auto packages = Resolver(dir, *home, *repository).run(for_tests);
    if (packages)
        if (auto r = enable_features(*packages, for_tests, features); !r)
            return r.error();
    return packages;
}
