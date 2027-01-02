module cxx;

import core;
import algo;
import collections;
import env;
import fmt;
import fs;
import text;

namespace cxx {

// The newest version that is not yanked, and that is compatible with `wanted`, unless this is "".
static Result<const IndexEntry*> choose_version(Repository& repository, Str name, Str wanted) {
    Option<Version> minimum;
    if (!wanted.is_empty()) {
        minimum = parse_version(wanted, 1);
        if (!minimum)
            return Error(fmt::format("'{}' is not a version such as '0.1'", wanted));
    }
    auto index = repository.index(name);
    if (!index)
        return index.error();
    if (index->is_empty())
        return Error(fmt::format("there is no package '{}' in '{}'", name, repository.location()));
    const IndexEntry* best = nullptr;
    for (const IndexEntry& entry : *index)  // they are sorted
        if (!entry.yanked && (!minimum || accepts(*minimum, entry.version)))
            best = &entry;
    if (!best && minimum)
        return Error(fmt::format("no published version of '{}' satisfies {}", name, wanted));
    if (!best)
        return Error(fmt::format("all versions of '{}' are yanked", name));
    return best;
}

Result<String> install_package(Str package) {
    auto parts = text::split_once(package, "@");
    Str name = parts ? parts->before : package, wanted = parts ? parts->after : Str();
    if (parts && wanted.is_empty())
        return Error(fmt::format("the version is missing after '{}'", package));
    if (Str reason = check_package_name(name); !reason.is_empty())
        return Error(fmt::format("'{}' cannot be a package name: {}", name, reason));

    auto home = home_directory();
    if (!home)
        return home.error();
    auto location = repository_location(*home);
    if (!location)
        return location.error();
    Repository repository(*location, *home);
    auto entry = choose_version(repository, name, wanted);
    if (!entry)
        return entry.error();
    Version version = (*entry)->version;
    auto source = fetch_package(*home, repository, name, **entry);
    if (!source)
        return source.error();
    auto sources = find_sources(*source);
    if (!sources)
        return sources.error();
    if (!algo::any(*sources, [](const Source& s) { return s.kind == SourceKind::program; }))
        return Error(fmt::format("'{}' is a library, so there is no program to install", name), "", 0,
                     fmt::format("'cxx add {}' makes it a dependency of your package", name));

    // Other builds use the files in `packages`, so do not write there.
    String work = fs::join(*home, "install"), directory = fs::join(work, name);
    if (auto r = os::make_directories(work); !r)
        return r.error();
    auto lock = os::lock_file(fs::join(work, "lock"));
    if (!lock)
        return lock.error();
    if (auto r = os::remove_tree(directory); !r)
        return r.error();
    if (auto copied = copy_package(*source, directory); !copied)
        return copied.error();
    // Only published packages count, not those of a workspace: neither the one where the author
    // works, nor one above ~/.cxx.
    if (auto r = os::remove_file(fs::join(directory, "workspace.toml")); !r)
        return r.error();
    if (auto r = os::write_file(fs::join(work, "workspace.toml"), "directories = []\n"); !r)
        return r.error();
    auto program = build(directory, {.release = true});
    if (!program)
        return program.error();

    String bin = fs::join(*home, "bin");
    if (auto r = os::make_directories(bin); !r)
        return r.error();
    // In one step: the old program may be running.
    if (auto r = os::rename(*program, fs::join(bin, name)); !r)
        return r.error();
    if (auto r = os::remove_tree(directory); !r)
        return r.error();
    auto path = env::variable("PATH");
    if (!path || !algo::contains(text::split(*path, ":"), bin))
        warn(fmt::format("'{}' is not in PATH", bin),
             "add it there, or start the program with its full name");
    return fmt::format("Installed {} {} in '{}'", name, version, bin);
}

}  // namespace cxx
