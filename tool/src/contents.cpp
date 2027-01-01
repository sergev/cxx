#include "contents.hpp"

#include <algorithm>

#include "os.hpp"
#include "path.hpp"
#include "sha256.hpp"

static Result<void> add_files(std::vector<std::string>& files, const std::string& root,
                              const std::string& inside) {
    auto entries = os::list_directory(inside.empty() ? root : path::join(root, inside));
    if (!entries)
        return entries.error();
    for (const auto& entry : *entries) {
        if (entry.name.starts_with('.') ||
            (inside.empty() && (entry.name == "build" || entry.name == "cxx.lock")))
            continue;
        std::string name = path::join(inside, entry.name);
        for (char c : entry.name)
            if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f || c == '\\')
                return Error{"this file name cannot be used in a package", path::join(root, name)};
        switch (entry.kind) {
        case os::EntryKind::file:
            files.push_back(name);
            break;
        case os::EntryKind::directory:
            if (auto r = add_files(files, root, name); !r)
                return r;
            break;
        case os::EntryKind::link:
            return Error{"a package cannot contain symbolic links", path::join(root, name)};
        case os::EntryKind::other:
            return Error{"this is not an ordinary file", path::join(root, name)};
        }
    }
    return {};
}

Result<std::vector<std::string>> package_files(const std::string& dir) {
    std::vector<std::string> files;
    if (auto r = add_files(files, dir, ""); !r)
        return r.error();
    // By the whole path: "a.b" comes before "a/b".
    std::ranges::sort(files);
    return files;
}

static std::string checksum_line(const std::string& contents, const std::string& file) {
    return sha256(contents) + "  " + file + "\n";
}

Result<std::string> package_checksum(const std::string& dir) {
    auto files = package_files(dir);
    if (!files)
        return files.error();
    std::string lines;
    for (const auto& file : *files) {
        auto contents = os::read_file(path::join(dir, file));
        if (!contents)
            return contents.error();
        lines += checksum_line(*contents, file);
    }
    return "sha256:" + sha256(lines);
}

Result<std::string> copy_package(const std::string& from, const std::string& to) {
    auto files = package_files(from);
    if (!files)
        return files.error();
    if (auto r = os::make_new_directory(to); !r)
        return r.error();
    std::string lines;
    for (const auto& file : *files) {
        auto contents = os::read_file(path::join(from, file));
        if (!contents)
            return contents.error();
        std::string target = path::join(to, file);
        if (auto r = os::make_directories(path::parent(target)); !r)
            return r.error();
        if (auto r = os::write_file(target, *contents); !r)
            return r.error();
        lines += checksum_line(*contents, file);
    }
    return "sha256:" + sha256(lines);
}
