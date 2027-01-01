module cxx;

import core;
import algo;
import collections;
import crypto;
import fmt;
import fs;
import text;

namespace cxx {

static bool is_left_out(Str directory, Str name) {
    return text::starts_with(name, ".") ||
           (directory.is_empty() && (name == "build" || name == "cxx.lock"));
}

static bool has_bad_character(Str name) {
    return algo::any(name, [](char c) {
        return static_cast<u8>(c) < 0x20 || c == 0x7f || c == '\\';
    });
}

Str check_published_path(Str path) {
    Str directory;
    for (Str name : text::split(path, "/")) {
        if (name.is_empty() || name == "." || name == "..")
            return "the path is not simple";
        if (is_left_out(directory, name))
            return "packages are published without such files";
        if (has_bad_character(name))
            return "this file name cannot be used in a package";
        directory = path;  // not at the top any more
    }
    return "";
}

static Result<void> add_files(Vec<String>& files, Str root, Str inside) {
    auto entries = os::list_directory(fs::join(root, inside));
    if (!entries)
        return entries.error();
    for (const fs::Entry& entry : *entries) {
        if (is_left_out(inside, entry.name))
            continue;
        String name = fs::join(inside, entry.name);
        auto wrong = [&](Str message) { return Error(message, fs::join(root, name)); };
        if (has_bad_character(entry.name))
            return wrong("this file name cannot be used in a package");
        switch (entry.kind) {
        case fs::FileKind::file:
            files.push(core::move(name));
            break;
        case fs::FileKind::directory:
            if (auto r = add_files(files, root, name); !r)
                return r;
            break;
        case fs::FileKind::link: return wrong("a package cannot contain symbolic links");
        case fs::FileKind::other: return wrong("this is not an ordinary file");
        }
    }
    return {};
}

Result<Vec<String>> package_files(Str directory) {
    Vec<String> files;
    if (auto r = add_files(files, directory, ""); !r)
        return r.error();
    // By the whole path: "a.b" comes before "a/b".
    algo::sort(files);
    return files;
}

bool has_license(const Vec<String>& files) {
    return algo::any(files, [](Str file) {
        String name = text::to_ascii_upper(file);
        return text::starts_with(name, "LICENSE") || text::starts_with(name, "LICENCE") ||
               text::starts_with(name, "COPYING");
    });
}

// Calls a function for each file and its contents, and returns the checksum.
static Result<String> visit_files(Str directory,
                                  core::FunctionRef<Result<void>(Str, Span<const u8>)> visit) {
    auto files = package_files(directory);
    if (!files)
        return files.error();
    crypto::Hasher lines;
    for (Str file : *files) {
        auto contents = os::read_bytes(fs::join(directory, file));
        if (!contents)
            return contents.error();
        if (auto r = visit(file, *contents); !r)
            return r.error();
        lines.add(fmt::format("{}  {}\n", checksum_of(*contents), file));
    }
    return text::concat("sha256:", hex_of(lines.finish()));
}

Result<String> package_checksum(Str directory) {
    return visit_files(directory, [](Str, Span<const u8>) { return Result<void>(); });
}

Result<String> copy_package(Str from, Str to) {
    if (auto r = package_files(from); !r)
        return r.error();
    if (auto r = os::make_new_directory(to); !r)
        return r.error();
    return visit_files(from, [&](Str file, Span<const u8> contents) -> Result<void> {
        String target = fs::join(to, file);
        if (auto r = os::make_directories(*fs::parent(target)); !r)
            return r;
        return os::write_file(target, contents);
    });
}

}  // namespace cxx
