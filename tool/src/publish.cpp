module cxx;

import core;
import algo;
import collections;
import fmt;
import fs;
import text;

namespace cxx {

// The dependencies in the form of the index. Only published packages can be dependencies of
// published ones: nobody else has the local directories.
static Result<Vec<NamedRequirement>> index_dependencies(const Manifest& manifest,
                                                        const Vec<Dependency>& list) {
    Vec<NamedRequirement> result;
    for (const Dependency& dependency : list) {
        if (dependency.version.is_empty())
            return Error("a package with a 'path' or 'git' dependency cannot be published",
                         manifest.file, dependency.line,
                         fmt::format("replace it by a version, such as {} = \"0.1\"", dependency.name));
        result.push({dependency.name.clone(), *parse_version(dependency.version, 1)});
    }
    return result;
}

static Result<void> check_published(const Manifest& manifest, Repository& repository) {
    for (const auto* list : {&manifest.dependencies, &manifest.macos_dependencies,
                             &manifest.linux_dependencies}) {
        for (const Dependency& dependency : *list) {
            auto index = repository.index(dependency.name);
            if (!index)
                return index.error();
            Version minimum = *parse_version(dependency.version, 1);
            if (!algo::any(*index, [&](const IndexEntry& entry) {
                    return !entry.yanked && accepts(minimum, entry.version);
                }))
                return Error(fmt::format("dependency '{}' {} is not in the repository",
                                         dependency.name, minimum),
                             manifest.file, dependency.line, "publish it first");
        }
    }
    return {};
}

static Result<IndexEntry> make_entry(const Manifest& manifest) {
    IndexEntry entry{.version = *parse_version(manifest.version, 3)};
    struct {
        const Vec<Dependency>& from;
        Vec<NamedRequirement>& to;
    } lists[] = {{manifest.dependencies, entry.dependencies},
                 {manifest.macos_dependencies, entry.macos_dependencies},
                 {manifest.linux_dependencies, entry.linux_dependencies}};
    for (auto& [from, to] : lists) {
        auto dependencies = index_dependencies(manifest, from);
        if (!dependencies)
            return dependencies.error();
        to = *core::move(dependencies);
    }
    if (auto r = index_dependencies(manifest, manifest.dev_dependencies); !r)
        return r.error();
    return entry;
}

Result<String> publish_package(Str directory) {
    auto home = home_directory();
    if (!home)
        return home.error();
    auto repository_path = repository_location(*home);
    if (!repository_path)
        return repository_path.error();
    if (text::contains(*repository_path, "://"))
        return Error(fmt::format("cannot publish in '{}'", *repository_path), "", 0,
                     fmt::format("only a local repository can be changed yet; set 'default' in '{}' "
                                 "to its directory",
                                 fs::join(*home, "config.toml")));

    auto manifest = load_manifest(directory);
    if (!manifest)
        return manifest.error();
    auto entry = make_entry(*manifest);
    if (!entry)
        return entry.error();
    auto checksum = package_checksum(directory);
    if (!checksum)
        return checksum.error();

    Repository repository(*repository_path);

    // A published version stays forever, so make sure that it is not obviously broken.
    if (auto r = check_published(*manifest, repository); !r)
        return r.error();
    if (auto built = build(directory, {.quiet = true}); !built)
        return built.error();

    if (auto r = os::make_directories(fs::join(*repository_path, "index")); !r)
        return r.error();
    auto lock = os::lock_file(fs::join(*repository_path, ".lock"));
    if (!lock)
        return lock.error();
    // Read the index only now: it may have changed before this process got the lock.
    String index_file = repository.index_file(manifest->name);
    auto index = load_index(index_file);
    if (!index)
        return index.error();
    String title = fmt::format("{} {}", manifest->name, entry->version);
    if (auto same = algo::find_if(*index, [&](const IndexEntry& e) { return e.version == entry->version; })) {
        if (same->checksum == *checksum)
            return fmt::format("{} is already published", title);
        return Error(fmt::format("{} is already published, with other contents", title),
                     manifest->file, 0,
                     "published versions never change; increase 'version' to publish again");
    }

    auto files = package_files(directory);
    if (!files)
        return files.error();
    if (!has_license(*files))
        warn(fmt::format("{} has no LICENSE", title),
             "users get only these files, and cannot know what they may do with them; add one to the "
             "next version");

    String target = repository.package_directory(manifest->name, entry->version);
    String temporary = text::concat(target, ".tmp");
    if (auto r = os::make_directories(*fs::parent(target)); !r)
        return r.error();
    // Both can only be left from an attempt that was interrupted: the index does not have them.
    for (Str old : {temporary.as_str(), target.as_str()})
        if (auto r = os::remove_tree(old); !r)
            return r.error();
    auto copied = copy_package(directory, temporary);
    if (!copied)
        return copied.error();
    entry->checksum = *core::move(copied);
    if (auto r = os::rename(temporary, target); !r)
        return r.error();
    index->push(*core::move(entry));
    algo::sort_by_key(*index, [](const IndexEntry& e) { return e.version; });
    if (auto r = os::write_file(index_file, format_index(*index)); !r)
        return r.error();
    return fmt::format("Published {} in '{}'", title, *repository_path);
}

}  // namespace cxx
