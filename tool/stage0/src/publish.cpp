#include "publish.hpp"

#include <algorithm>

#include "build.hpp"
#include "contents.hpp"
#include "manifest.hpp"
#include "os.hpp"
#include "path.hpp"
#include "repository.hpp"

// The dependencies in the form of the index. Only published packages can be dependencies of
// published ones: nobody else has the local directories.
static Result<std::vector<NamedRequirement>> index_dependencies(const Manifest& manifest,
                                                                const std::vector<Dependency>& list) {
    std::vector<NamedRequirement> result;
    for (const auto& dependency : list) {
        if (dependency.version.empty())
            return Error{"a package with a 'path' or 'git' dependency cannot be published",
                         manifest.file, dependency.line,
                         "replace it by a version, such as " + dependency.name + " = \"0.1\""};
        result.push_back({dependency.name, *parse_version(dependency.version, 1)});
    }
    return result;
}

static Result<void> check_published(const Manifest& manifest, const std::vector<Dependency>& list,
                                    Repository& repository) {
    for (const auto& dependency : list) {
        auto index = repository.index(dependency.name);
        if (!index)
            return index.error();
        Version minimum = *parse_version(dependency.version, 1);
        if (std::ranges::none_of(**index, [&](const IndexEntry& entry) {
                return !entry.yanked && accepts(minimum, entry.version);
            }))
            return Error{"dependency '" + dependency.name + "' " + minimum.text() +
                             " is not in the repository",
                         manifest.file, dependency.line, "publish it first"};
    }
    return {};
}

Result<std::string> publish_package(const std::string& dir) {
    const std::string file = path::join(dir, "cxx.toml");
    auto text = os::read_file(file);
    if (!text)
        return text.error();
    auto manifest = parse_manifest(*text, file);
    if (!manifest)
        return manifest.error();

    IndexEntry entry{.version = *parse_version(manifest->version, 3)};
    for (auto [list, target] :
         {std::pair{&manifest->dependencies, &entry.dependencies},
          std::pair{&manifest->macos_dependencies, &entry.macos_dependencies},
          std::pair{&manifest->linux_dependencies, &entry.linux_dependencies}}) {
        auto dependencies = index_dependencies(*manifest, *list);
        if (!dependencies)
            return dependencies.error();
        *target = *dependencies;
    }
    if (auto r = index_dependencies(*manifest, manifest->dev_dependencies); !r)
        return r.error();
    auto checksum = package_checksum(dir);
    if (!checksum)
        return checksum.error();

    auto home = home_directory();
    if (!home)
        return home.error();
    auto repository_dir = repository_directory(*home);
    if (!repository_dir)
        return repository_dir.error();
    const std::string title = manifest->name + " " + manifest->version;

    // A published version stays forever, so make sure that it is not obviously broken.
    {
        Repository repository(*repository_dir);
        for (const auto* list : {&manifest->dependencies, &manifest->macos_dependencies,
                                 &manifest->linux_dependencies})
            if (auto r = check_published(*manifest, *list, repository); !r)
                return r.error();
    }
    if (auto built = build(dir, {.quiet = true}); !built)
        return built.error();

    if (auto r = os::make_directories(path::join(*repository_dir, "index")); !r)
        return r.error();
    auto lock = os::FileLock::acquire(path::join(*repository_dir, ".lock"));
    if (!lock)
        return lock.error();
    // Read the index again: it may have changed before this process got the lock.
    Repository repository(*repository_dir);
    auto old_index = repository.index(manifest->name);
    if (!old_index)
        return old_index.error();
    Index index = **old_index;
    if (auto same = std::ranges::find(index, entry.version, &IndexEntry::version);
        same != index.end()) {
        if (same->checksum == *checksum)
            return title + " is already published";
        return Error{title + " is already published, with other contents", file, 0,
                     "published versions never change; increase 'version' to publish again"};
    }

    const std::string target = repository.package_dir(manifest->name, entry.version);
    const std::string temporary = target + ".tmp";
    if (auto r = os::make_directories(path::parent(target)); !r)
        return r.error();
    // Both can only be left from an attempt that was interrupted: the index does not have them.
    for (const auto& old : {temporary, target})
        if (auto r = os::remove_tree(old); !r)
            return r.error();
    auto copied = copy_package(dir, temporary);
    if (!copied)
        return copied.error();
    entry.checksum = *copied;
    if (auto r = os::rename_path(temporary, target); !r)
        return r.error();
    index.push_back(entry);
    std::ranges::sort(index, {}, &IndexEntry::version);
    if (auto r = os::write_file(repository.index_file(manifest->name), format_index(index)); !r)
        return r.error();
    return "Published " + title + " in '" + *repository_dir + "'";
}
