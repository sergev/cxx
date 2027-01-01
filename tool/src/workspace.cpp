module cxx;

import core;
import collections;
import fmt;
import fs;
import text;
import toml;

namespace cxx {

// Adds the packages in a directory of the list.
static Result<void> add_members(Map<String, String>& members, Str directory, Str file, i32 line) {
    auto entries = os::list_directory(directory);
    if (!entries)
        return Error(entries.error().message.as_str(), file, line);
    for (const fs::Entry& entry : *entries) {
        String package = fs::join(directory, entry.name);
        if (text::starts_with(entry.name, ".") || entry.kind != fs::FileKind::directory ||
            !fs::exists(fs::join(package, "cxx.toml")))
            continue;
        // If the manifest is wrong, the error appears when the package is needed.
        auto manifest = load_manifest(package);
        Str name = manifest ? manifest->name : entry.name;
        auto other = members.find(name);
        if (!other)
            members.insert(String(name), core::move(package));
        else if (*other != package)
            return Error(fmt::format("two members are called '{}'", name), file, line,
                         fmt::format("they are in '{}' and '{}'", *other, package));
    }
    return {};
}

Result<Map<String, String>> find_workspace_members(Str directory) {
    Map<String, String> members;
    Option<Str> base = directory;
    while (base && !fs::exists(fs::join(*base, "workspace.toml")))
        base = fs::parent(*base);
    if (!base)
        return members;

    String file = fs::join(*base, "workspace.toml");
    auto text = os::read_text(file);
    if (!text)
        return text.error();
    auto root = parse_toml(*text, file);
    if (!root)
        return root.error();
    for (const toml::Value& member : root->members)
        if (member.key != "directories" || member.kind != toml::Kind::array)
            return Error("only 'directories', an array, is allowed here", file, member.line);
    auto directories = root->find("directories");
    if (!directories)
        return Error("'directories' is missing", file);
    for (const toml::Value& item : directories->items) {
        if (item.kind != toml::Kind::string)
            return Error("'directories' must contain strings", file, item.line);
        auto path = os::real_path(fs::join(*base, item.string));
        if (!path)
            return Error(path.error().message.as_str(), file, item.line);
        if (auto r = add_members(members, *path, file, item.line); !r)
            return r.error();
    }
    return members;
}

}  // namespace cxx
