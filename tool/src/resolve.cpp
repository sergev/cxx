// Finds all packages of a build: local ones, those from Git, and published ones.
module cxx;

import core;
import algo;
import collections;
import fmt;
import fs;
import text;

namespace cxx {

class Resolver {
public:
    Resolver(Str root, Str home, Str repository)
        : root_(root), home_(home), repository_(repository, home) {}

    Result<Vec<Package>> run(const Goal& goal) {
        if (auto r = read_lock(); !r)
            return r.error();
        auto members = find_workspace_members(root_);
        if (!members)
            return members.error();
        members_ = *core::move(members);

        if (auto r = add_local({.directory = root_.clone()}); !r)
            return r.error();
        root_name_ = (*packages_.begin()).key.clone();
        if (auto r = load_waiting(); !r)
            return r.error();
        if (auto r = select(); !r)
            return r.error();
        if (auto r = write_lock(); !r)
            return r.error();
        return collect(goal);
    }

private:
    // A package directory that has to be loaded, and the dependency that leads to it.
    struct Waiting {
        String directory{};
        String name{};  // what the dependency calls it; "" for the main package
        String file{};  // the manifest with the dependency
        i32 line = 0;
        String label{};
    };

    String root_, root_name_{}, home_;
    Repository repository_;
    Lock lock_{};  // as it was read
    bool has_lock_ = false;
    Map<String, String> members_{};
    bool uses_members_ = false;

    Map<String, Package> packages_{};  // local ones, and later also published ones
    Deque<Waiting> waiting_{};
    Vec<Requirement> requirements_{};  // of local packages, for published ones
    Vec<LockedPackage> from_git_{};
    Map<String, const IndexEntry*> selected_{};
    Vec<String> order_{};   // the packages that are needed, each after its dependencies
    Vec<String> active_{};  // the packages whose dependencies are being added

    String lock_file() const { return fs::join(root_, "cxx.lock"); }

    Result<void> read_lock() {
        String file = lock_file();
        if (!fs::exists(file))
            return {};
        auto text = os::read_text(file);
        if (!text)
            return text.error();
        auto lock = parse_lock(*text, file);
        if (!lock)
            return lock.error();
        lock_ = *core::move(lock);
        has_lock_ = true;
        return {};
    }

    Result<void> load_waiting() {
        while (auto next = waiting_.pop_front())
            if (auto r = add_local(*next); !r)
                return r;
        return {};
    }

    // Loads the manifest of a local package and looks at its dependencies.
    Result<void> add_local(const Waiting& from) {
        auto blame = [&](Str message, Str note = "") {
            return Error(message, from.file, from.line, note);
        };
        if (!from.name.is_empty() && !fs::exists(fs::join(from.directory, "cxx.toml")))
            return blame(fmt::format("dependency '{}' has no cxx.toml in '{}'", from.name,
                                     from.directory));
        auto manifest = load_manifest(from.directory);
        if (!manifest)
            return manifest.error();
        if (!from.name.is_empty() && manifest->name != from.name)
            return blame(fmt::format("dependency '{}' is a package called '{}'", from.name,
                                     manifest->name),
                         "both names must be the same");
        if (auto other = packages_.find(manifest->name)) {
            if (other->directory == from.directory)
                return {};
            return blame(fmt::format("two different packages are called '{}'", manifest->name),
                         fmt::format("they are in '{}' and '{}'", other->directory, from.directory));
        }

        bool is_root = from.directory == root_;
        for (const auto* list : {&manifest->dependencies, &manifest->macos_dependencies,
                                 &manifest->linux_dependencies, &manifest->dev_dependencies}) {
            if (list == &manifest->dev_dependencies && !is_root)
                continue;
            for (const Dependency& dependency : *list)
                if (auto r = add_dependency(dependency, *manifest, from.directory); !r)
                    return r;
        }
        String name = manifest->name.clone();
        auto member = members_.find(name);
        bool is_member = member && *member == from.directory;
        packages_.insert(core::move(name), {.directory = from.directory.clone(),
                                            .manifest = *core::move(manifest),
                                            .label = from.label.clone(),
                                            .is_member = is_member});
        return {};
    }

    Result<void> add_dependency(const Dependency& dependency, const Manifest& manifest,
                                Str directory) {
        if (!dependency.version.is_empty()) {
            requirements_.push({dependency.name.clone(), *parse_version(dependency.version, 1),
                                manifest.name.clone(), manifest.file.clone(), dependency.line});
            return {};
        }
        if (!dependency.path.is_empty()) {
            auto target = os::real_path(fs::join(directory, dependency.path));
            if (!target)
                return Error(fmt::format("dependency '{}': {}", dependency.name,
                                         target.error().message),
                             manifest.file, dependency.line);
            waiting_.push({.directory = *core::move(target),
                                .name = dependency.name.clone(),
                                .file = manifest.file.clone(),
                                .line = dependency.line});
            return {};
        }

        Str commit;
        for (const LockedPackage& locked : lock_.packages)
            if (locked.name == dependency.name && locked.git == dependency.git &&
                locked.tag == dependency.tag)
                commit = locked.commit;
        auto checkout = fetch_git(home_, dependency.name, dependency.git, dependency.tag, commit);
        if (!checkout)
            return Error(checkout.error().message.as_str(), manifest.file, dependency.line,
                         checkout.error().note);
        waiting_.push({.directory = core::move(checkout->directory),
                            .name = dependency.name.clone(),
                            .file = manifest.file.clone(),
                            .line = dependency.line,
                            .label = text::concat(dependency.name, "-", dependency.tag)});
        if (!algo::any(from_git_, [&](const LockedPackage& p) { return p.name == dependency.name; }))
            from_git_.push({.name = dependency.name.clone(),
                            .git = dependency.git.clone(),
                            .tag = dependency.tag.clone(),
                            .commit = core::move(checkout->commit)});
        return {};
    }

    // Whether a local package satisfies the requirement. Loads it if it is a workspace member.
    Result<bool> is_local(const Requirement& requirement) {
        if (!packages_.contains(requirement.name)) {
            auto member = members_.find(requirement.name);
            if (!member)
                return false;
            waiting_.push({.directory = member->clone(),
                                .name = requirement.name.clone(),
                                .file = requirement.file.clone(),
                                .line = requirement.line});
            if (auto r = load_waiting(); !r)
                return r.error();
        }
        const Package& package = packages_[requirement.name];
        uses_members_ |= members_.contains(requirement.name) && requirement.name != root_name_;
        Version version = *parse_version(package.manifest.version, 3);
        if (!accepts(requirement.minimum, version))
            return Error(fmt::format("'{}' needs '{}' {}, but the local package has version {}",
                                     requirement.by, requirement.name, requirement.minimum, version),
                         requirement.file, requirement.line,
                         fmt::format("the local package is in '{}'", package.directory));
        return true;
    }

    Result<void> select() {
        LockedVersions locked;
        for (const LockedPackage& package : lock_.packages)
            if (package.git.is_empty())
                locked.insert(package.name.clone(), {package.version, package.checksum.clone()});

        auto select_once = [&](bool keep) {
            Selector selector(repository_, locked, keep);
            // The list grows while workspace members are loaded.
            usize added = 0;
            auto add_new = [&] {
                while (added < requirements_.size())
                    selector.add(requirements_[added++].clone());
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
        for (Selected& selected : *result)
            selected_.insert(core::move(selected.name), selected.entry);
        return {};
    }

    // The requirements that local packages do not satisfy, for cxx.lock.
    Vec<String> requirement_texts() const {
        Vec<String> texts;
        for (const Requirement& requirement : requirements_)
            if (!packages_.contains(requirement.name))
                texts.push(fmt::format("{} {}", requirement.name, requirement.minimum));
        algo::sort(texts);
        texts.truncate(algo::unique(texts));
        return texts;
    }

    Result<void> write_lock() {
        if (uses_members_)
            return {};
        Lock lock{requirement_texts(), core::move(from_git_)};
        for (LockedPackage& package : lock.packages)
            package.version = *parse_version(packages_[package.name].manifest.version, 3);
        for (auto [name, entry] : selected_)
            lock.packages.push({.name = name.clone(),
                                .version = entry->version,
                                .checksum = entry->checksum.clone()});
        algo::sort_by_key(lock.packages, [](const LockedPackage& p) -> Str { return p.name; });
        if (lock.packages.is_empty() && !has_lock_)
            return {};
        String text = format_lock(lock);
        if (has_lock_ && format_lock(lock_) == text)
            return {};
        return os::write_file(lock_file(), text);
    }

    // Gets the files of all packages that this build needs from a server, several at once.
    Result<void> fetch_all(const Goal& goal) {
        if (!repository_.is_remote())
            return {};
        Vec<String> names;
        names.push(root_name_.clone());
        auto add = [&](Str name) {
            if (!algo::contains(names, name))
                names.emplace(name);
        };
        Vec<PublishedPackage> published;
        for (usize i = 0; i < names.size(); i++) {
            String name = names[i].clone();
            if (auto local = packages_.find(name)) {
                for (const Dependency* dependency :
                     local->manifest.active_dependencies(goal.is_dev() && name == root_name_))
                    add(dependency->name);
            } else if (auto selected = selected_.find(name)) {
                const IndexEntry& entry = **selected;
                published.push({name.clone(), &entry});
                for (const auto* list : {&entry.dependencies, os::is_macos ? &entry.macos_dependencies
                                                                           : &entry.linux_dependencies})
                    for (const NamedRequirement& dependency : *list)
                        add(dependency.name);
            }
        }
        return fetch_remote_packages(home_, repository_, published);
    }

    // The packages that this build needs, each after its dependencies.
    Result<Vec<Package>> collect(const Goal& goal) {
        if (auto r = fetch_all(goal); !r)
            return r.error();
        if (auto r = add_to_order(root_name_, core::none, ""); !r)
            return r.error();
        if (goal.is_dev()) {
            // The package itself is complete now, so its tests and examples may
            // use packages that need it.
            if (auto r = use_goal(packages_[root_name_], goal); !r)
                return r.error();
            // Loading published packages moves the others, so do not refer to the manifest.
            Vec<Dependency> dependencies = core::move(packages_[root_name_].manifest.dev_dependencies);
            String file = packages_[root_name_].manifest.file.clone();
            for (const Dependency& dependency : dependencies)
                if (auto r = add_to_order(dependency.name, dependency, file); !r)
                    return r.error();
            packages_[root_name_].manifest.dev_dependencies = core::move(dependencies);
            order_.retain([&](const String& name) { return name != root_name_; });
            order_.push(root_name_.clone());
        }
        Vec<Package> result;
        for (Str name : order_)
            result.push(*packages_.take(name));
        return result;
    }

    Result<void> add_to_order(Str name, Option<const Dependency&> from, Str file) {
        auto blame = [&](Str message, Str note = "") {
            return Error(message, file, from ? from->line : 0, note);
        };
        if (auto start = algo::position_of(active_, name))
            return blame(fmt::format("packages depend on each other: {} -> {}",
                                     text::join(algo::skip(active_, *start), " -> "), name));
        if (algo::contains(order_, name))
            return {};

        if (!packages_.contains(name))
            if (auto r = load_published(name); !r)
                return r;
        Package& package = packages_[name];
        auto sources = find_sources(package.directory);
        if (!sources)
            return sources.error();
        package.sources = *core::move(sources);
        if (from && !package.has(SourceKind::library))
            return blame(fmt::format("dependency '{}' is not a library", name),
                         "a library has the file src/lib.cppm");

        // The entries of the Map may move, but not the lists and texts inside them.
        active_.emplace(name);
        Str manifest_file = package.manifest.file;
        for (const Dependency* dependency : package.manifest.active_dependencies())
            if (auto r = add_to_order(dependency->name, *dependency, manifest_file); !r)
                return r;
        (void)active_.pop();
        order_.emplace(name);
        return {};
    }

    Result<void> load_published(Str name) {
        auto selected = selected_.find(name);
        if (!selected)
            return Error(fmt::format("the index of the repository does not mention '{}', which "
                                     "another package needs",
                                     name));
        const IndexEntry& entry = **selected;
        auto directory = fetch_package(home_, repository_, name, entry);
        if (!directory)
            return directory.error();
        auto manifest = load_manifest(*directory);
        if (!manifest)
            return manifest.error();
        if (manifest->name != name || parse_version(manifest->version, 3) != entry.version)
            return Error(fmt::format("this is not '{}' {}, as the index of the repository says", name,
                                     entry.version),
                         manifest->file);
        packages_.insert(String(name), {.directory = *core::move(directory),
                                        .manifest = *core::move(manifest),
                                        .label = fmt::format("{}-{}", name, entry.version)});
        return {};
    }
};

// Enables a feature and those that it enables. Returns false if there is no such feature.
static bool enable(Package& package, Str name) {
    auto feature = package.manifest.find_feature(name);
    if (!feature)
        return false;
    if (algo::contains(package.features, name))
        return true;
    package.features.emplace(name);
    for (Str other : feature->enables)
        enable(package, other);
    return true;
}

// A feature that any package asks for is enabled for all of them, since there is only one copy
// of each package in a build.
static Result<void> enable_features(Vec<Package>& packages, const Goal& goal,
                                    const Vec<String>& features) {
    Package& main_package = *packages.last();
    for (Str name : features)
        if (!enable(main_package, name))
            return Error(fmt::format("the package has no feature '{}'", name),
                         main_package.manifest.file);
    for (Package& package : packages)
        enable(package, "default");
    for (const Package& package : packages) {
        bool is_dev = goal.is_dev() && &package == &main_package;
        for (const Dependency* dependency : package.manifest.active_dependencies(is_dev))
            for (Package& other : packages)
                if (other.manifest.name == dependency->name)
                    for (Str name : dependency->features)
                        if (!enable(other, name))
                            return Error(fmt::format("package '{}' has no feature '{}'",
                                                     dependency->name, name),
                                         package.manifest.file, dependency->line);
    }
    for (Package& package : packages)
        algo::sort(package.features);
    return {};
}

Result<Vec<Package>> load_packages(Str directory, const Goal& goal, const Vec<String>& features) {
    auto home = home_directory();
    if (!home)
        return home.error();
    auto repository = repository_location(*home);
    if (!repository)
        return repository.error();
    auto packages = Resolver(directory, *home, *repository).run(goal);
    if (packages)
        if (auto r = enable_features(*packages, goal, features); !r)
            return r.error();
    return packages;
}

}  // namespace cxx
