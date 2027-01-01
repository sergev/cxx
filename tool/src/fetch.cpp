module cxx;

import core;
import algo;
import collections;
import fmt;
import fs;
import io;
import process;
import sha256;
import text;

namespace cxx {

// Waits until no other cxx process changes the files in ~/.cxx.
static Result<fs::File> lock_home(Str home) {
    if (auto r = os::make_directories(home); !r)
        return r.error();
    return os::lock_file(fs::join(home, "lock"));
}

// With the checksum in the name, packages from different repositories cannot be confused.
static String package_directory(Str home, Str name, const IndexEntry& entry) {
    return fmt::format("{}/packages/{}/{}-{}", home, name, entry.version,
                       entry.checksum.slice(7, 7 + 16));
}

// Compares the checksum of a complete package, and only then gives it its final name.
static Result<void> accept_package(Str temporary, Str directory, Str name, const IndexEntry& entry,
                                   Str checksum, Str source) {
    if (checksum != entry.checksum) {
        (void)os::remove_tree(temporary);
        return Error(fmt::format("the files of '{}' {} do not match the checksum in the index",
                                 name, entry.version),
                     source, 0, "the package was damaged or changed after it was published");
    }
    return os::rename(temporary, directory);
}

static Result<void> unpack_package(Str archive, Str directory, Str name, const IndexEntry& entry,
                                   Str url) {
    String temporary = text::concat(directory, ".tmp");
    if (auto r = os::remove_tree(temporary); !r)
        return r;
    auto data = os::read_bytes(archive);
    if (!data)
        return data.error();
    auto unpacked = unpack_archive(*data, fmt::format("'{}' {}", name, entry.version),
                                   fmt::format("{}-{}", name, entry.version), temporary);
    auto checksum = unpacked ? package_checksum(temporary) : Result<String>(unpacked.error());
    if (!checksum) {
        (void)os::remove_tree(temporary);
        return checksum.error();
    }
    return accept_package(temporary, directory, name, entry, *checksum, url);
}

Result<void> fetch_remote_packages(Str home, const Repository& repository,
                                   const Vec<PublishedPackage>& packages) {
    auto is_missing = [&](const PublishedPackage& p) {
        return !fs::exists(package_directory(home, p.name, *p.entry));
    };
    if (!repository.is_remote() || !algo::any(packages, is_missing))
        return {};
    auto lock = lock_home(home);
    if (!lock)
        return lock.error();
    // Another process may have got some of them meanwhile.
    Vec<Download> files;
    Vec<const PublishedPackage*> missing;
    for (const PublishedPackage& package : packages) {
        if (!is_missing(package))
            continue;
        String directory = package_directory(home, package.name, *package.entry);
        if (auto r = os::make_directories(*fs::parent(directory)); !r)
            return r;
        files.push({fmt::format("packages/{}/{}.zip", package.name, package.entry->version),
                    text::concat(directory, ".zip.tmp")});
        missing.push(&package);
        io::eprintln("Downloading {} {}", package.name, package.entry->version);
    }
    auto results = download(repository.location(), files, archive_limit);
    Result<void> outcome;
    if (!results)
        outcome = results.error();
    for (usize i = 0; i < missing.size(); i++) {
        auto& [name, entry] = *missing[i];
        if (outcome) {
            const DownloadResult& result = (*results)[i];
            String url = fmt::format("{}/{}", repository.location(), files[i].path);
            if (result.status == DownloadStatus::ok)
                outcome = unpack_package(files[i].file, package_directory(home, name, *entry), name,
                                         *entry, url);
            else if (result.status == DownloadStatus::missing)
                outcome = Error(fmt::format("the files of '{}' {} are missing in the repository",
                                            name, entry->version),
                                url);
            else
                outcome = Error(fmt::format("cannot download '{}'", url), "", 0, result.reason);
        }
        (void)os::remove_file(files[i].file);
    }
    return outcome;
}

Result<String> fetch_package(Str home, const Repository& repository, Str name,
                             const IndexEntry& entry) {
    String directory = package_directory(home, name, entry);
    if (fs::exists(directory))
        return directory;
    if (repository.is_remote()) {
        Vec<PublishedPackage> one;
        one.push({String(name), &entry});
        if (auto r = fetch_remote_packages(home, repository, one); !r)
            return r.error();
        return directory;
    }
    auto lock = lock_home(home);
    if (!lock)
        return lock.error();
    if (fs::exists(directory))
        return directory;  // another process was faster

    String source = repository.package_directory(name, entry.version);
    if (!fs::is_directory(source))
        return Error(fmt::format("the files of '{}' {} are missing in the repository", name,
                                 entry.version),
                     source);
    // The directory gets its name when it is complete.
    String temporary = text::concat(directory, ".tmp");
    if (auto r = os::make_directories(*fs::parent(directory)); !r)
        return r.error();
    if (auto r = os::remove_tree(temporary); !r)
        return r.error();
    auto checksum = copy_package(source, temporary);
    if (!checksum)
        return checksum.error();
    if (auto r = accept_package(temporary, directory, name, entry, *checksum, source); !r)
        return r.error();
    return directory;
}

static Str last_line(Str text) {
    text = text::trim_end(text);
    auto end = text::last_position_of(text, "\n");
    return end ? text.slice_from(*end + 1) : text;
}

Result<Checkout> fetch_git(Str home, Str name, Str url, Str tag, Str commit) {
    String base = fmt::format("{}/git/{}-{}", home, name, sha256::hex_of(url).slice(0, 16));
    if (!commit.is_empty())
        if (String directory = fs::join(base, commit); fs::exists(directory))
            return Checkout{core::move(directory), String(commit)};

    auto git = process::find_program("git");
    if (!git)
        return Error(fmt::format("'{}' comes from Git, but the program 'git' is not found", name));
    auto lock = lock_home(home);
    if (!lock)
        return lock.error();
    String temporary = fs::join(base, "new.tmp");
    if (auto r = os::remove_tree(temporary); !r)
        return r.error();
    if (auto r = os::make_directories(temporary); !r)
        return r.error();

    // Runs Git. Returns what it writes, or the message and what Git says.
    auto run = [&](std::initializer_list<Str> arguments, Str message) -> Result<String> {
        // The explicit directories override GIT_DIR, which is set when cxx runs in a hook.
        auto all = strings({text::concat("--git-dir=", temporary, "/.git"),
                            text::concat("--work-tree=", temporary), "-c", "core.autocrlf=false",
                            "-c", "core.symlinks=true"});
        append(all, arguments);
        auto output = os::capture(*git, all, temporary);
        if (!output)
            return output.error();
        if (output->status != 0) {
            (void)os::remove_tree(temporary);
            return Error(message, "", 0, text::concat("git says: ", last_line(output->err)));
        }
        return core::move(output->out);
    };

    if (auto r = run({"init", "-q"}, "git cannot create a repository"); !r)
        return r.error();
    if (auto r = run({"fetch", "-q", "--depth=1", "--no-tags", "--", url, text::concat("refs/tags/", tag)},
                     fmt::format("cannot get the tag '{}' of '{}' from '{}'", tag, name, url));
        !r)
        return r.error();
    auto parsed = run({"rev-parse", "--verify", "-q", "FETCH_HEAD^{commit}"},
                      fmt::format("the tag '{}' of '{}' is not a commit", tag, name));
    if (!parsed)
        return parsed.error();
    Str found = last_line(*parsed);
    if (!commit.is_empty() && found != commit) {
        // The tag was moved. Many servers still give out the old commit.
        if (auto r = run({"fetch", "-q", "--depth=1", "--no-tags", "--", url, commit},
                         fmt::format("the tag '{}' of '{}' was moved, and the commit in cxx.lock is "
                                     "not available",
                                     tag, name));
            !r)
            return r.error();
        found = commit;
    }
    if (auto r = run({"checkout", "-q", "--detach", found},
                     fmt::format("git cannot write the files of '{}'", name));
        !r)
        return r.error();

    String directory = fs::join(base, found);
    if (fs::exists(directory)) {
        if (auto r = os::remove_tree(temporary); !r)
            return r.error();
    } else if (auto r = os::rename(temporary, directory); !r) {
        return r.error();
    }
    return Checkout{core::move(directory), String(found)};
}

}  // namespace cxx
