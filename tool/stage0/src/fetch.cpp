#include "fetch.hpp"

#include "contents.hpp"
#include "os.hpp"
#include "path.hpp"
#include "sha256.hpp"

// Waits until no other cxx process changes the files in ~/.cxx.
static Result<os::FileLock> lock_home(const std::string& home) {
    if (auto r = os::make_directories(home); !r)
        return r.error();
    return os::FileLock::acquire(path::join(home, "lock"));
}

Result<std::string> fetch_package(const std::string& home, const Repository& repository,
                                  const std::string& name, const IndexEntry& entry) {
    // With the checksum in the name, packages from different repositories cannot be confused.
    const std::string version = entry.version.text();
    const std::string dir = path::join(home, "packages/" + name + "/" + version + "-" +
                                                 entry.checksum.substr(7, 16));
    if (os::exists(dir))
        return dir;
    auto lock = lock_home(home);
    if (!lock)
        return lock.error();
    if (os::exists(dir))
        return dir;  // another process was faster

    const std::string source = repository.package_dir(name, entry.version);
    if (!os::is_directory(source))
        return Error{"the files of '" + name + "' " + version + " are missing in the repository",
                     source};
    // The directory gets its name when it is complete.
    const std::string temporary = dir + ".tmp";
    if (auto r = os::make_directories(path::parent(dir)); !r)
        return r.error();
    if (auto r = os::remove_tree(temporary); !r)
        return r.error();
    auto checksum = copy_package(source, temporary);
    if (!checksum)
        return checksum.error();
    if (*checksum != entry.checksum) {
        (void)os::remove_tree(temporary);
        return Error{"the files of '" + name + "' " + version +
                         " do not match the checksum in the index",
                     source, 0, "the package was damaged or changed after it was published"};
    }
    if (auto r = os::rename_path(temporary, dir); !r)
        return r.error();
    return dir;
}

static std::string last_line(std::string text) {
    while (text.ends_with('\n'))
        text.pop_back();
    return text.substr(text.rfind('\n') + 1);
}

Result<Checkout> fetch_git(const std::string& home, const std::string& name, const std::string& url,
                           const std::string& tag, const std::string& commit) {
    const std::string base = path::join(home, "git/" + name + "-" + sha256(url).substr(0, 16));
    if (!commit.empty() && os::exists(path::join(base, commit)))
        return Checkout{path::join(base, commit), commit};

    auto git = os::find_program("git");
    if (!git)
        return Error{"'" + name + "' comes from Git, but the program 'git' is not found"};
    auto lock = lock_home(home);
    if (!lock)
        return lock.error();
    const std::string temporary = base + "/new.tmp";
    if (auto r = os::remove_tree(temporary); !r)
        return r.error();
    if (auto r = os::make_directories(temporary); !r)
        return r.error();

    // The explicit directories override GIT_DIR, which is set when cxx runs in a hook.
    auto run = [&](std::vector<std::string> arguments) {
        arguments.insert(arguments.begin(),
                         {*git, "--git-dir=" + temporary + "/.git", "--work-tree=" + temporary,
                          "-c", "core.autocrlf=false", "-c", "core.symlinks=true"});
        return os::capture(arguments, temporary);
    };
    auto fail = [&](const std::string& message, const os::Output& output) {
        (void)os::remove_tree(temporary);
        return Error{message, "", 0, "git says: " + last_line(output.err)};
    };

    auto created = run({"init", "-q"});
    if (!created)
        return created.error();
    if (created->status != 0)
        return fail("git cannot create a repository", *created);
    auto fetched = run({"fetch", "-q", "--depth=1", "--no-tags", "--", url, "refs/tags/" + tag});
    if (!fetched)
        return fetched.error();
    if (fetched->status != 0)
        return fail("cannot get the tag '" + tag + "' of '" + name + "' from '" + url + "'",
                    *fetched);
    auto parsed = run({"rev-parse", "--verify", "-q", "FETCH_HEAD^{commit}"});
    if (!parsed)
        return parsed.error();
    std::string found = last_line(parsed->out);
    if (parsed->status != 0 || found.size() < 40)
        return fail("the tag '" + tag + "' of '" + name + "' is not a commit", *parsed);
    if (!commit.empty() && found != commit) {
        // The tag was moved. Many servers still give out the old commit.
        fetched = run({"fetch", "-q", "--depth=1", "--no-tags", "--", url, commit});
        if (!fetched)
            return fetched.error();
        if (fetched->status != 0)
            return fail("the tag '" + tag + "' of '" + name +
                            "' was moved, and the commit in cxx.lock is not available",
                        *fetched);
        found = commit;
    }
    auto checked_out = run({"checkout", "-q", "--detach", found});
    if (!checked_out)
        return checked_out.error();
    if (checked_out->status != 0)
        return fail("git cannot write the files of '" + name + "'", *checked_out);

    const std::string dir = path::join(base, found);
    if (os::exists(dir)) {
        if (auto r = os::remove_tree(temporary); !r)
            return r.error();
    } else if (auto r = os::rename_path(temporary, dir); !r) {
        return r.error();
    }
    return Checkout{dir, found};
}
