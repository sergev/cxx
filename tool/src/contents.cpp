module cxx;

import core;
import algo;
import collections;
import fmt;
import fs;
import sha256;
import text;

namespace cxx {

static Result<void> add_files(Vec<String>& files, Str root, Str inside) {
    auto entries = os::list_directory(fs::join(root, inside));
    if (!entries)
        return entries.error();
    for (const fs::Entry& entry : *entries) {
        if (text::starts_with(entry.name, ".") ||
            (inside.is_empty() && (entry.name == "build" || entry.name == "cxx.lock")))
            continue;
        String name = fs::join(inside, entry.name);
        auto wrong = [&](Str message) { return Error(message, fs::join(root, name)); };
        if (algo::any(entry.name.as_str(), [](char c) {
                return static_cast<u8>(c) < 0x20 || c == 0x7f || c == '\\';
            }))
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

// Calls a function for each file and its contents, and returns the checksum.
static Result<String> visit_files(Str directory,
                                  core::FunctionRef<Result<void>(Str, Span<const u8>)> visit) {
    auto files = package_files(directory);
    if (!files)
        return files.error();
    sha256::Hasher lines;
    for (Str file : *files) {
        auto contents = os::read_bytes(fs::join(directory, file));
        if (!contents)
            return contents.error();
        if (auto r = visit(file, *contents); !r)
            return r.error();
        lines.add(fmt::format("{}  {}\n", sha256::hex_of(*contents), file));
    }
    return text::concat("sha256:", lines.finish_hex());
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
