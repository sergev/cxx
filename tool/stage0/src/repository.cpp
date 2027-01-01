#include "repository.hpp"

#include <algorithm>

#include "manifest.hpp"
#include "os.hpp"
#include "path.hpp"
#include "text.hpp"
#include "toml.hpp"

using toml::Kind;

Result<std::string> home_directory() {
    if (auto chosen = os::variable("CXX_HOME"); chosen && !chosen->empty()) {
        if (!chosen->starts_with('/'))
            return Error{"CXX_HOME must be an absolute path, not '" + *chosen + "'"};
        return *chosen;
    }
    auto home = os::variable("HOME");
    if (!home || home->empty())
        return Error{"neither CXX_HOME nor HOME is set"};
    return path::join(*home, ".cxx");
}

Result<std::string> repository_directory(const std::string& home) {
    const std::string file = path::join(home, "config.toml");
    if (!os::exists(file))
        return path::join(home, "repo");
    auto text = os::read_file(file);
    if (!text)
        return text.error();
    auto root = toml::parse(*text, file);
    if (!root)
        return root.error();
    std::string result = path::join(home, "repo");
    for (const auto& section : root->members) {
        if (section.key != "repository" || section.kind != Kind::table)
            return Error{"unknown setting '" + section.key + "'", file, section.line};
        for (const auto& setting : section.members) {
            if (setting.key != "default")
                return Error{"unknown key '" + setting.key + "' in [repository]", file, setting.line};
            if (setting.kind != Kind::string)
                return Error{"'default' must be a string", file, setting.line};
            if (setting.string.find("://") != std::string::npos)
                return Error{"remote repositories are not supported yet", file, setting.line};
            if (!setting.string.starts_with('/'))
                return Error{"'default' must be an absolute path", file, setting.line};
            result = setting.string;
        }
    }
    return result;
}

Result<Index> parse_index(std::string_view text, const std::string& file) {
    auto root = toml::parse(text, file);
    if (!root)
        return root.error();
    auto error = [&](int line, const std::string& message) { return Error{message, file, line}; };
    Index index;
    for (const auto& list : root->members) {
        if (list.key != "version" || list.kind != Kind::array)
            return error(list.line, "unknown key '" + list.key + "' in the index");
        for (const auto& item : list.items) {
            IndexEntry entry;
            bool has_version = false;
            for (const auto& member : item.members) {
                auto wrong = [&] {
                    return error(member.line, "wrong value for '" + member.key + "' in the index");
                };
                if (member.key == "version") {
                    auto version = member.kind == Kind::string ? parse_version(member.string, 3)
                                                               : std::nullopt;
                    if (!version)
                        return wrong();
                    entry.version = *version;
                    has_version = true;
                } else if (member.key == "checksum") {
                    if (member.kind != Kind::string || !member.string.starts_with("sha256:") ||
                        member.string.size() != 7 + 64)
                        return wrong();
                    entry.checksum = member.string;
                } else if (member.key == "yanked") {
                    if (member.kind != Kind::boolean)
                        return wrong();
                    entry.yanked = member.boolean;
                } else if (member.key == "dependencies" || member.key == "macos-dependencies" ||
                           member.key == "linux-dependencies") {
                    auto& target = member.key == "dependencies"         ? entry.dependencies
                                   : member.key == "macos-dependencies" ? entry.macos_dependencies
                                                                        : entry.linux_dependencies;
                    if (member.kind != Kind::table)
                        return wrong();
                    for (const auto& dependency : member.members) {
                        auto minimum = dependency.kind == Kind::string
                                           ? parse_version(dependency.string, 1)
                                           : std::nullopt;
                        if (!minimum || !check_package_name(dependency.key).empty())
                            return wrong();
                        target.push_back({dependency.key, *minimum});
                    }
                } else {
                    return error(member.line, "unknown key '" + member.key + "' in the index");
                }
            }
            if (!has_version || entry.checksum.empty())
                return error(item.line, "an entry of the index has no version or no checksum");
            index.push_back(std::move(entry));
        }
    }
    std::ranges::sort(index, {}, &IndexEntry::version);
    auto same = std::ranges::adjacent_find(index, {}, &IndexEntry::version);
    if (same != index.end())
        return error(0, "version " + same->version.text() + " appears twice in the index");
    return index;
}

static std::string format_dependencies(const std::string& key,
                                       const std::vector<NamedRequirement>& list) {
    std::string text;
    for (const auto& dependency : list)
        text += (text.empty() ? " " : ", ") + dependency.name + " = \"" +
                dependency.minimum.text() + "\"";
    return key + " = {" + text + (text.empty() ? "}\n" : " }\n");
}

std::string format_index(const Index& index) {
    std::string text;
    for (const auto& entry : index) {
        text += std::string(text.empty() ? "" : "\n") + "[[version]]\nversion = \"" +
                entry.version.text() + "\"\nchecksum = \"" + entry.checksum +
                "\"\nyanked = " + (entry.yanked ? "true\n" : "false\n") +
                format_dependencies("dependencies", entry.dependencies);
        if (!entry.macos_dependencies.empty())
            text += format_dependencies("macos-dependencies", entry.macos_dependencies);
        if (!entry.linux_dependencies.empty())
            text += format_dependencies("linux-dependencies", entry.linux_dependencies);
    }
    return text;
}

std::string Repository::index_file(const std::string& name) const {
    return path::join(dir_, "index/" + name + ".toml");
}

std::string Repository::package_dir(const std::string& name, const Version& version) const {
    return path::join(dir_, "packages/" + name + "/" + version.text());
}

Result<const Index*> Repository::index(const std::string& name) {
    if (auto found = loaded_.find(name); found != loaded_.end())
        return &found->second;
    Index index;
    const std::string file = index_file(name);
    if (os::exists(file)) {
        auto text = os::read_file(file);
        if (!text)
            return text.error();
        auto parsed = parse_index(*text, file);
        if (!parsed)
            return parsed.error();
        index = std::move(*parsed);
    }
    return &loaded_.emplace(name, std::move(index)).first->second;
}
