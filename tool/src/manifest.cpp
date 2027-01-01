module cxx;

import core;
import algo;
import collections;
import fmt;
import fs;
import text;
import toml;

using toml::Kind;

namespace cxx {

static bool is_digit(char c) { return c >= '0' && c <= '9'; }
static bool is_lower(char c) { return c >= 'a' && c <= 'z'; }

Option<const Feature&> Manifest::find_feature(Str wanted) const {
    return algo::find_if(features, [&](const Feature& feature) { return feature.name == wanted; });
}

Vec<const Dependency*> Manifest::active_dependencies(bool for_tests) const {
    Vec<const Dependency*> result;
    for (const Dependency& dependency : dependencies)
        result.push(&dependency);
    for (const Dependency& dependency : os::is_macos ? macos_dependencies : linux_dependencies)
        result.push(&dependency);
    if (for_tests)
        for (const Dependency& dependency : dev_dependencies)
            result.push(&dependency);
    return result;
}

Option<const Dependency&> Manifest::find_dependency(Str wanted, bool for_tests) const {
    for (const Dependency* dependency : active_dependencies(for_tests))
        if (dependency->name == wanted)
            return *dependency;
    return core::none;
}

static constexpr Str reserved_names[] = {
    "alignas", "alignof", "and", "and_eq", "asm", "auto", "bitand", "bitor", "bool", "break",
    "case", "catch", "char", "char16_t", "char32_t", "char8_t", "class", "co_await", "co_return",
    "co_yield", "compl", "concept", "const", "const_cast", "consteval", "constexpr", "constinit",
    "continue", "contract_assert", "decltype", "default", "delete", "do", "double", "dynamic_cast",
    "else", "enum", "explicit", "export", "extern", "false", "final", "float", "for", "friend",
    "goto", "if", "import", "inline", "int", "long", "main", "module", "mutable", "namespace",
    "new", "noexcept", "not", "not_eq", "nullptr", "operator", "or", "or_eq", "override",
    "private", "protected", "public", "register", "reinterpret_cast", "requires", "return",
    "short", "signed", "sizeof", "static", "static_assert", "static_cast", "struct", "switch",
    "template", "this", "thread_local", "throw", "true", "try", "typedef", "typeid", "typename",
    "union", "unsigned", "using", "virtual", "void", "volatile", "wchar_t", "while", "xor",
    "xor_eq",
};

Str check_package_name(Str name) {
    if (name.is_empty() || !is_lower(name[0]))
        return "it must start with a lowercase letter";
    for (char c : name)
        if (!is_lower(c) && !is_digit(c) && c != '_')
            return "only lowercase letters, digits and underscores are allowed";
    if (text::contains(name, "__"))
        return "names with two underscores in a row are reserved";
    if (algo::contains(reserved_names, name))
        return "the word has a special meaning in C++";
    if (auto rest = text::strip_prefix(name, "std"); rest && algo::all(*rest, is_digit))
        return "'std' is reserved for the C++ standard library";
    return "";
}

class Loader {
public:
    explicit Loader(Str file) { manifest.file = String(file); }

    Result<Manifest> load(const toml::Value& root) {
        if (auto r = allow(root, "the manifest",
                           {"package", "dependencies", "dev-dependencies", "features", "target",
                            "profile"});
            !r)
            return r.error();
        for (const toml::Value& member : root.members)
            if (member.kind != Kind::table)
                return error(member.line, fmt::format("'{}' must be a table", member.key));

        auto package = root.find("package");
        if (!package)
            return error(0, "the section [package] is missing");
        if (auto r = load_package(*package); !r)
            return r.error();
        if (auto table = root.find("dependencies"))
            if (auto r = load_dependencies(*table, manifest.dependencies); !r)
                return r.error();
        if (auto table = root.find("dev-dependencies"))
            if (auto r = load_dependencies(*table, manifest.dev_dependencies); !r)
                return r.error();
        if (auto table = root.find("features"))
            if (auto r = load_features(*table); !r)
                return r.error();
        if (auto table = root.find("target"))
            if (auto r = load_targets(*table); !r)
                return r.error();
        if (auto table = root.find("profile"))
            if (auto r = load_profiles(*table); !r)
                return r.error();
        return core::move(manifest);
    }

private:
    Manifest manifest;

    Error error(i32 line, Str message) const { return Error(message, manifest.file, line); }

    Result<void> allow(const toml::Value& table, Str where, std::initializer_list<Str> keys) const {
        for (const toml::Value& member : table.members)
            if (!algo::contains(keys, member.key))
                return error(member.line, fmt::format("unknown key '{}' in {}", member.key, where));
        return {};
    }

    Result<void> expect(const toml::Value& member, Kind kind) const {
        if (member.kind == kind)
            return {};
        return error(member.line, fmt::format("'{}' must be {}", member.key, toml::name(kind)));
    }

    Error wrong_name(const toml::Value& member, Str name, Str reason) const {
        return error(member.line, fmt::format("'{}' cannot be a package name: {}", name, reason));
    }

    Result<void> load_package(const toml::Value& package) {
        if (auto r = allow(package, "[package]", {"name", "version", "description", "license"}); !r)
            return r;
        for (const toml::Value& member : package.members) {
            if (auto r = expect(member, Kind::string); !r)
                return r;
            const String& text = member.string;
            if (member.key == "name") {
                manifest.name = text.clone();
                if (Str reason = check_package_name(text); !reason.is_empty())
                    return wrong_name(member, text, reason);
            } else if (member.key == "version") {
                manifest.version = text.clone();
                if (!parse_version(text, 3))
                    return error(member.line,
                                 fmt::format("'{}' is not a version such as '0.1.0'", text));
            } else if (member.key == "description") {
                manifest.description = text.clone();
            } else {
                manifest.license = text.clone();
            }
        }
        for (Str key : {Str("name"), Str("version")})
            if (!package.find(key))
                return error(package.line, fmt::format("'{}' is missing in [package]", key));
        return {};
    }

    Result<void> check_requirement(const toml::Value& member, Str version) const {
        if (!parse_version(version, 1))
            return error(member.line, fmt::format("'{}' is not a version such as '0.1'", version));
        return {};
    }

    Result<void> load_dependencies(const toml::Value& table, Vec<Dependency>& list) const {
        for (const toml::Value& member : table.members) {
            if (Str reason = check_package_name(member.key); !reason.is_empty())
                return wrong_name(member, member.key, reason);
            if (member.key == manifest.name)
                return error(member.line, "the package depends on itself");

            Dependency dependency{.name = member.key.clone(), .line = member.line};
            if (member.kind == Kind::string) {
                dependency.version = member.string.clone();
                if (auto r = check_requirement(member, dependency.version); !r)
                    return r;
            } else if (member.kind == Kind::table) {
                if (auto r = load_details(member, dependency); !r)
                    return r;
            } else {
                return error(member.line, fmt::format("dependency '{}' must be a version or a table",
                                                      member.key));
            }
            list.push(core::move(dependency));
        }
        return {};
    }

    // The form name = { ... }
    Result<void> load_details(const toml::Value& table, Dependency& dependency) const {
        String title = fmt::format("dependency '{}'", table.key);
        if (auto r = allow(table, title, {"version", "path", "git", "tag", "features"}); !r)
            return r;
        for (const toml::Value& part : table.members) {
            if (part.key == "features") {
                if (auto r = expect(part, Kind::array); !r)
                    return r;
                for (const toml::Value& item : part.items) {
                    if (item.kind != Kind::string)
                        return error(item.line, "'features' must contain strings");
                    dependency.features.push(item.string.clone());
                }
                continue;
            }
            if (auto r = expect(part, Kind::string); !r)
                return r;
            if (part.string.is_empty())
                return error(part.line, fmt::format("'{}' is empty", part.key));
            (part.key == "version" ? dependency.version
             : part.key == "path"  ? dependency.path
             : part.key == "git"   ? dependency.git
                                   : dependency.tag) = part.string.clone();
        }
        if (!dependency.version.is_empty() + !dependency.path.is_empty() +
                !dependency.git.is_empty() != 1)
            return error(table.line,
                         fmt::format("{} needs one of 'version', 'path' and 'git'", title));
        if (!dependency.version.is_empty())
            if (auto r = check_requirement(table, dependency.version); !r)
                return r;
        if (dependency.git.is_empty() != dependency.tag.is_empty())
            return error(table.line,
                         fmt::format("'git' and 'tag' must be used together in {}", title));
        return {};
    }

    Result<void> load_features(const toml::Value& features) {
        for (const toml::Value& member : features.members) {
            // The name becomes a part of a macro.
            if (!algo::all(member.key.as_str(),
                           [](char c) { return is_lower(c) || is_digit(c) || c == '_'; }))
                return error(member.line,
                             fmt::format("'{}' cannot be the name of a feature: only lowercase "
                                         "letters, digits and underscores are allowed",
                                         member.key));
            if (auto r = expect(member, Kind::array); !r)
                return r;
            Feature feature{.name = member.key.clone()};
            for (const toml::Value& item : member.items) {
                if (item.kind != Kind::string || !features.find(item.string))
                    return error(item.line, fmt::format("feature '{}' must list names of other "
                                                        "features",
                                                        member.key));
                feature.enables.push(item.string.clone());
            }
            manifest.features.push(core::move(feature));
        }
        return {};
    }

    Result<void> load_targets(const toml::Value& targets) {
        if (auto r = allow(targets, "[target]", {"macos", "linux"}); !r)
            return r;
        for (const toml::Value& member : targets.members) {
            if (auto r = expect(member, Kind::table); !r)
                return r;
            if (auto r = allow(member, fmt::format("[target.{}]", member.key), {"dependencies"}); !r)
                return r;
            auto& list = member.key == "macos" ? manifest.macos_dependencies
                                               : manifest.linux_dependencies;
            for (const toml::Value& part : member.members) {
                if (auto r = expect(part, Kind::table); !r)
                    return r;
                if (auto r = load_dependencies(part, list); !r)
                    return r;
            }
            for (const Dependency& dependency : list)
                for (const Dependency& common : manifest.dependencies)
                    if (common.name == dependency.name)
                        return error(dependency.line,
                                     fmt::format("dependency '{}' is already in [dependencies]",
                                                 dependency.name));
        }
        return {};
    }

    Result<void> load_profiles(const toml::Value& profiles) {
        if (auto r = allow(profiles, "[profile]", {"debug", "release"}); !r)
            return r;
        for (const toml::Value& member : profiles.members) {
            if (auto r = expect(member, Kind::table); !r)
                return r;
            if (auto r = allow(member, fmt::format("[profile.{}]", member.key),
                               {"opt-level", "debug"});
                !r)
                return r;
            Profile& profile = member.key == "debug" ? manifest.debug_profile
                                                     : manifest.release_profile;
            for (const toml::Value& part : member.members) {
                bool is_level = part.key == "opt-level";
                if (auto r = expect(part, is_level ? Kind::integer : Kind::boolean); !r)
                    return r;
                if (is_level && (part.integer < 0 || part.integer > 3))
                    return error(part.line, "'opt-level' must be from 0 to 3");
                if (is_level)
                    profile.opt_level = static_cast<i32>(part.integer);
                else
                    profile.debug = part.boolean;
            }
        }
        return {};
    }
};

Result<toml::Value> parse_toml(Str text, Str file) {
    auto root = toml::parse(text);
    if (!root)
        return Error(root.error().message(), file, root.error().line);
    return *core::move(root);
}

Result<Manifest> parse_manifest(Str text, Str file) {
    auto root = parse_toml(text, file);
    if (!root)
        return root.error();
    return Loader(file).load(*root);
}

Result<Manifest> load_manifest(Str directory) {
    String file = fs::join(directory, "cxx.toml");
    auto text = os::read_text(file);
    if (!text)
        return text.error();
    return parse_manifest(*text, file);
}

}  // namespace cxx
