module cxx;

import core;
import algo;
import collections;
import env;
import fmt;
import fs;
import text;
import toml;

using toml::Kind;

namespace cxx {

Result<String> home_directory() {
    if (Str chosen = env::variable("CXX_HOME").value_or(""); !chosen.is_empty()) {
        if (!fs::is_absolute(chosen))
            return Error(fmt::format("CXX_HOME must be an absolute path, not '{}'", chosen));
        return String(chosen);
    }
    auto home = env::home_directory();
    if (!home)
        return Error("neither CXX_HOME nor HOME is set");
    return fs::join(*home, ".cxx");
}

Result<String> repository_directory(Str home) {
    String result = fs::join(home, "repo");
    String file = fs::join(home, "config.toml");
    if (!fs::exists(file))
        return result;
    auto text = os::read_text(file);
    if (!text)
        return text.error();
    auto root = parse_toml(*text, file);
    if (!root)
        return root.error();
    for (const toml::Value& section : root->members) {
        if (section.key != "repository" || section.kind != Kind::table)
            return Error(fmt::format("unknown setting '{}'", section.key), file, section.line);
        for (const toml::Value& setting : section.members) {
            auto wrong = [&](Str message) { return Error(message, file, setting.line); };
            if (setting.key != "default")
                return wrong(fmt::format("unknown key '{}' in [repository]", setting.key));
            if (setting.kind != Kind::string)
                return wrong("'default' must be a string");
            if (text::contains(setting.string, "://"))
                return wrong("remote repositories are not supported yet");
            if (!fs::is_absolute(setting.string))
                return wrong("'default' must be an absolute path");
            result = setting.string.clone();
        }
    }
    return result;
}

static Result<IndexEntry> parse_entry(const toml::Value& item, Str file) {
    IndexEntry entry;
    bool has_version = false;
    for (const toml::Value& member : item.members) {
        auto wrong = [&] {
            return Error(fmt::format("wrong value for '{}' in the index", member.key), file,
                         member.line);
        };
        if (member.key == "version") {
            if (member.kind != Kind::string)
                return wrong();
            auto version = parse_version(member.string, 3);
            if (!version)
                return wrong();
            entry.version = *version;
            has_version = true;
        } else if (member.key == "checksum") {
            if (member.kind != Kind::string || !text::starts_with(member.string, "sha256:") ||
                member.string.size() != 7 + 64)
                return wrong();
            entry.checksum = member.string.clone();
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
            for (const toml::Value& dependency : member.members) {
                auto minimum = dependency.kind == Kind::string ? parse_version(dependency.string, 1)
                                                               : core::none;
                if (!minimum || !check_package_name(dependency.key).is_empty())
                    return wrong();
                target.push({dependency.key.clone(), *minimum});
            }
        } else {
            return Error(fmt::format("unknown key '{}' in the index", member.key), file, member.line);
        }
    }
    if (!has_version || entry.checksum.is_empty())
        return Error("an entry of the index has no version or no checksum", file, item.line);
    return entry;
}

Result<Index> parse_index(Str text, Str file) {
    auto root = parse_toml(text, file);
    if (!root)
        return root.error();
    Index index;
    for (const toml::Value& list : root->members) {
        if (list.key != "version" || list.kind != Kind::array)
            return Error(fmt::format("unknown key '{}' in the index", list.key), file, list.line);
        for (const toml::Value& item : list.items) {
            auto entry = parse_entry(item, file);
            if (!entry)
                return entry.error();
            index.push(*core::move(entry));
        }
    }
    algo::sort_by_key(index, [](const IndexEntry& entry) { return entry.version; });
    for (usize i = 1; i < index.size(); i++)
        if (index[i].version == index[i - 1].version)
            return Error(fmt::format("version {} appears twice in the index", index[i].version),
                         file);
    return index;
}

static void append_dependencies(String& out, Str key, const Vec<NamedRequirement>& list) {
    fmt::append(out, "{} = {{", key);
    for (auto [i, dependency] : algo::enumerate(list))
        fmt::append(out, "{}{} = \"{}\"", i == 0 ? Str(" ") : Str(", "), dependency.name,
                    dependency.minimum);
    out.append(list.is_empty() ? Str("}\n") : Str(" }\n"));
}

String format_index(const Index& index) {
    String result;
    for (const IndexEntry& entry : index) {
        if (!result.is_empty())
            result.append("\n");
        fmt::append(result, "[[version]]\nversion = \"{}\"\nchecksum = \"{}\"\nyanked = {}\n",
                    entry.version, entry.checksum, entry.yanked);
        append_dependencies(result, "dependencies", entry.dependencies);
        if (!entry.macos_dependencies.is_empty())
            append_dependencies(result, "macos-dependencies", entry.macos_dependencies);
        if (!entry.linux_dependencies.is_empty())
            append_dependencies(result, "linux-dependencies", entry.linux_dependencies);
    }
    return result;
}

Result<Index> load_index(Str file) {
    if (!fs::exists(file))
        return Index();
    auto text = os::read_text(file);
    if (!text)
        return text.error();
    return parse_index(*text, file);
}

String Repository::index_file(Str name) const {
    return fmt::format("{}/index/{}.toml", directory_, name);
}

String Repository::package_directory(Str name, const Version& version) const {
    return fmt::format("{}/packages/{}/{}", directory_, name, version);
}

Result<Span<const IndexEntry>> Repository::index(Str name) {
    if (auto found = loaded_.find(name))
        return Span<const IndexEntry>(*found);
    auto index = load_index(index_file(name));
    if (!index)
        return index.error();
    return Span<const IndexEntry>(
        loaded_.get_or_insert(String(name), [&] { return *core::move(index); }));
}

}  // namespace cxx
