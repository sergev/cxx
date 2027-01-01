#include "workspace.hpp"

#include "manifest.hpp"
#include "os.hpp"
#include "path.hpp"
#include "toml.hpp"

Result<std::map<std::string, std::string>> find_workspace_members(const std::string& dir) {
    std::map<std::string, std::string> members;
    std::string base = dir;
    while (!os::exists(path::join(base, "cxx-workspace.toml"))) {
        if (base == path::parent(base))
            return members;
        base = path::parent(base);
    }

    const std::string file = path::join(base, "cxx-workspace.toml");
    auto text = os::read_file(file);
    if (!text)
        return text.error();
    auto root = toml::parse(*text, file);
    if (!root)
        return root.error();
    for (const auto& member : root->members)
        if (member.key != "directories" || member.kind != toml::Kind::array)
            return Error{"only 'directories', an array, is allowed here", file, member.line};
    auto directories = root->find("directories");
    if (!directories)
        return Error{"'directories' is missing", file};

    for (const auto& item : directories->items) {
        if (item.kind != toml::Kind::string)
            return Error{"'directories' must contain strings", file, item.line};
        auto directory = os::real_path(path::join(base, item.string));
        if (!directory)
            return Error{directory.error().message, file, item.line};
        auto entries = os::list_directory(*directory);
        if (!entries)
            return Error{entries.error().message, file, item.line};
        for (const auto& entry : *entries) {
            const std::string package = path::join(*directory, entry.name);
            const std::string manifest_file = path::join(package, "cxx.toml");
            if (entry.name.starts_with('.') || entry.kind != os::EntryKind::directory ||
                !os::exists(manifest_file))
                continue;
            // If the manifest is wrong, the error appears when the package is needed.
            std::string name = entry.name;
            if (auto manifest_text = os::read_file(manifest_file))
                if (auto manifest = parse_manifest(*manifest_text, manifest_file))
                    name = manifest->name;
            auto [position, is_new] = members.insert({name, package});
            if (!is_new && position->second != package)
                return Error{"two members are called '" + name + "'", file, item.line,
                             "they are in '" + position->second + "' and '" + package + "'"};
        }
    }
    return members;
}
