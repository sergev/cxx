module cxx;

import core;
import algo;
import collections;
import env;
import fmt;
import fs;
import sha256;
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

Result<String> repository_location(Str home) {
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
            if (text::contains(setting.string, "://")) {
                if (Str reason = check_address(setting.string); !reason.is_empty())
                    return wrong(reason);
                Str address = setting.string;
                while (auto shorter = text::strip_suffix(address, "/"))
                    address = *shorter;
                result = String(address);
                continue;
            }
            if (!fs::is_absolute(setting.string))
                return wrong("'default' must be an absolute path or an address with 'https://'");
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
    return fmt::format("{}/index/{}.toml", location_, name);
}

String Repository::package_directory(Str name, const Version& version) const {
    return fmt::format("{}/packages/{}/{}", location_, name, version);
}

static constexpr usize index_limit = usize(8) << 20;

void Repository::store(Str name, Index index, bool is_current) {
    if (auto old = loaded_.find(name)) {
        replaced_.push(core::move(old->index));
        *old = {core::move(index), is_current};
    } else {
        loaded_.insert(String(name), {core::move(index), is_current});
    }
}

Result<void> Repository::load(const Vec<Wanted>& packages) {
    if (is_remote())
        return load_remote(packages);
    for (const Wanted& wanted : packages) {
        if (loaded_.contains(wanted.name))
            continue;
        auto index = load_index(index_file(wanted.name));
        if (!index)
            return index.error();
        store(wanted.name, *core::move(index), true);
    }
    return {};
}

Result<void> Repository::load_remote(const Vec<Wanted>& packages) {
    String cache = fmt::format("{}/index/{}", home_, sha256::hex_of(location_).slice(0, 16));
    auto cache_file = [&](Str name) { return fmt::format("{}/{}.toml", cache, name); };
    Vec<Str> names;
    for (const Wanted& wanted : packages) {
        auto known = loaded_.find(wanted.name);
        if (!known && fs::exists(cache_file(wanted.name))) {
            // A damaged copy is as good as none.
            if (auto index = load_index(cache_file(wanted.name))) {
                store(wanted.name, *core::move(index), false);
                known = loaded_.find(wanted.name);
            }
        }
        bool has_locked =
            known && wanted.locked && algo::any(known->index, [&](const IndexEntry& entry) {
                return entry.version == *wanted.locked && entry.checksum == wanted.checksum;
            });
        bool is_enough = has_locked || (known && known->is_current);
        if (!is_enough && !algo::contains(names, wanted.name))
            names.push(wanted.name);
    }
    if (names.is_empty())
        return {};

    auto temporary = fs::TemporaryDirectory::create();
    if (!temporary)
        return Error(fmt::format("cannot create a temporary directory: {}", temporary.error()));
    Vec<Download> files;
    for (Str name : names)
        files.push({fmt::format("index/{}.toml", name), temporary->join(name)});
    Vec<DownloadResult> results;
    if (!is_unavailable_) {
        auto downloaded = download(location_, files, index_limit);
        if (!downloaded)
            return downloaded.error();
        results = *core::move(downloaded);
    }
    for (auto [i, name] : algo::enumerate(names)) {
        String url = fmt::format("{}/{}", location_, files[i].path);
        auto status = results.is_empty() ? DownloadStatus::unavailable : results[i].status;
        Str reason = results.is_empty() ? Str("the server did not answer before") : results[i].reason;
        switch (status) {
        case DownloadStatus::ok: {
            auto text = os::read_text(files[i].file);
            if (!text)
                return Error("the index is not valid text", url);
            auto index = parse_index(*text, url);
            if (!index)
                return index.error();
            if (auto r = os::make_directories(cache); !r)
                return r;
            if (auto r = os::write_file(cache_file(name), *text); !r)
                return r;
            store(name, *core::move(index), true);
            break;
        }
        case DownloadStatus::missing: store(name, {}, true); break;
        case DownloadStatus::unavailable:
            if (auto known = loaded_.find(name)) {
                if (!is_unavailable_)
                    warn(fmt::format("cannot ask '{}' for new versions, so older information is used",
                                     location_),
                         reason);
                is_unavailable_ = known->is_current = true;
                break;
            }
            [[fallthrough]];
        case DownloadStatus::failed: return Error(fmt::format("cannot download '{}'", url), "", 0, reason);
        }
    }
    return {};
}

Result<Span<const IndexEntry>> Repository::index(Str name) {
    if (!loaded_.contains(name)) {
        Vec<Wanted> wanted;
        wanted.push({String(name), core::none, {}});
        if (auto r = load(wanted); !r)
            return r.error();
    }
    return Span<const IndexEntry>(loaded_[name].index);
}

}  // namespace cxx
