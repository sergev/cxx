module fs;

import core;
import sys;
import algo;
import collections;
import text;
import io;

namespace fs {

// Closes the directory at the end of a function.
struct OpenDirectory {
    sys::Directory directory;
    ~OpenDirectory() { sys::close_directory(directory); }
};

Result<Vec<Entry>> list(Str directory) {
    auto opened = sys::open_directory(directory);
    if (!opened)
        return io::Error(opened.error());
    OpenDirectory guard{*opened};
    Vec<Entry> result;
    for (;;) {
        auto entry = sys::read_directory(*opened);
        if (!entry)
            return io::Error(entry.error());
        if (!*entry)
            break;
        result.push({String((*entry)->name), (*entry)->kind});
    }
    algo::sort(result, [](const Entry& a, const Entry& b) { return a.name < b.name; });
    return result;
}

// Adds the contents of `directory`, whose path relative to the start is `prefix`.
static Result<void> add_tree(Str directory, Str prefix, Vec<Entry>& result) {
    auto entries = list(directory);
    if (!entries)
        return entries.error();
    for (Entry& entry : *entries) {
        String name = join(prefix, entry.name);
        String path = join(directory, entry.name);
        FileKind kind = entry.kind;
        result.push({name.clone(), kind});
        if (kind == FileKind::directory)
            if (auto r = add_tree(path, name, result); !r)
                return r;
    }
    return {};
}

Result<Vec<Entry>> list_tree(Str directory) {
    Vec<Entry> result;
    if (auto r = add_tree(directory, "", result); !r)
        return r.error();
    return result;
}

Result<void> make_directory(Str path) {
    if (auto r = sys::make_directory(path); !r)
        return io::Error(r.error());
    return {};
}

Result<void> make_directories(Str path) {
    auto first = make_directory(path);
    if (first || is_directory(path))
        return {};
    if (!first.error().is(io::ErrorKind::not_found))
        return first;
    auto above = parent(path);
    if (!above || path == ".")
        return first;
    if (auto r = make_directories(*above); !r)
        return r;
    // Another program may have made it in the meantime.
    auto second = make_directory(path);
    return second || is_directory(path) ? Result<void>() : second;
}

Result<void> remove_directory(Str path) {
    if (auto r = sys::remove_directory(path); !r)
        return io::Error(r.error());
    return {};
}

Result<void> remove_tree(Str path) {
    auto data = link_metadata(path);
    if (!data)
        return data.error().is(io::ErrorKind::not_found) ? Result<void>() : data.error();
    if (data->kind != FileKind::directory)
        return remove_file(path);
    auto entries = list(path);
    if (!entries)
        return entries.error();
    for (const Entry& entry : *entries) {
        String inner = join(path, entry.name);
        auto r = entry.kind == FileKind::directory ? remove_tree(inner) : remove_file(inner);
        if (!r)
            return r;
    }
    return remove_directory(path);
}

}  // namespace fs
