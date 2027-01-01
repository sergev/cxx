#include "manifest.hpp"

#include <algorithm>
#include <initializer_list>

#include "os.hpp"
#include "toml.hpp"
#include "version.hpp"

using toml::Kind;

static bool is_digit(char c) { return c >= '0' && c <= '9'; }
static bool is_lower(char c) { return c >= 'a' && c <= 'z'; }

const Dependency* Manifest::find_dependency(std::string_view wanted, bool for_tests) const {
    for (const auto* list : {&dependencies, os::is_macos ? &macos_dependencies : &linux_dependencies})
        for (const auto& dependency : *list)
            if (dependency.name == wanted)
                return &dependency;
    if (for_tests)
        for (const auto& dependency : dev_dependencies)
            if (dependency.name == wanted)
                return &dependency;
    return nullptr;
}

const Feature* Manifest::find_feature(std::string_view wanted) const {
    for (const auto& feature : features)
        if (feature.name == wanted)
            return &feature;
    return nullptr;
}

std::vector<Dependency> Manifest::active_dependencies() const {
    std::vector<Dependency> result = dependencies;
    const auto& system = os::is_macos ? macos_dependencies : linux_dependencies;
    result.insert(result.end(), system.begin(), system.end());
    return result;
}

static constexpr std::string_view reserved_names[] = {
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

std::string check_package_name(std::string_view name) {
    if (name.empty() || !is_lower(name[0]))
        return "it must start with a lowercase letter";
    for (char c : name)
        if (!is_lower(c) && !is_digit(c) && c != '_')
            return "only lowercase letters, digits and underscores are allowed";
    if (name.find("__") != name.npos)
        return "names with two underscores in a row are reserved";
    if (std::ranges::find(reserved_names, name) != std::end(reserved_names))
        return "the word has a special meaning in C++";
    if (name.starts_with("std") && std::ranges::all_of(name.substr(3), is_digit))
        return "'std' is reserved for the C++ standard library";
    return "";
}

namespace {

class Loader {
public:
    explicit Loader(const std::string& file) { manifest.file = file; }

    Result<Manifest> load(const toml::Value& root) {
        if (auto r = allow(root, "the manifest",
                           {"package", "dependencies", "dev-dependencies", "features", "target",
                            "profile"});
            !r)
            return r.error();
        for (const auto& member : root.members)
            if (member.kind != Kind::table)
                return error(member.line, "'" + member.key + "' must be a table");

        auto package = root.find("package");
        if (!package)
            return error(0, "the section [package] is missing");
        for (auto r : {load_package(*package),
                       load_dependencies(root.find("dependencies"), manifest.dependencies),
                       load_dependencies(root.find("dev-dependencies"), manifest.dev_dependencies),
                       load_features(root.find("features")), load_targets(root.find("target")),
                       load_profiles(root.find("profile"))})
            if (!r)
                return r.error();
        return manifest;
    }

private:
    Manifest manifest;

    Error error(int line, const std::string& message) const {
        return {message, manifest.file, line};
    }

    Result<void> allow(const toml::Value& table, const std::string& where,
                       std::initializer_list<std::string_view> keys) const {
        for (const auto& member : table.members)
            if (std::ranges::find(keys, member.key) == keys.end())
                return error(member.line, "unknown key '" + member.key + "' in " + where);
        return {};
    }

    Result<void> expect(const toml::Value& member, Kind kind) const {
        if (member.kind == kind)
            return {};
        return error(member.line, "'" + member.key + "' must be " + toml::name(kind));
    }

    Result<void> load_package(const toml::Value& package) {
        if (auto r = allow(package, "[package]", {"name", "version", "description", "license"}); !r)
            return r;
        for (const auto& member : package.members) {
            if (auto r = expect(member, Kind::string); !r)
                return r;
            const std::string& text = member.string;
            if (member.key == "name") {
                manifest.name = text;
                if (auto reason = check_package_name(text); !reason.empty())
                    return error(member.line, "'" + text + "' cannot be a package name: " + reason);
            } else if (member.key == "version") {
                manifest.version = text;
                if (!parse_version(text, 3))
                    return error(member.line, "'" + text + "' is not a version such as '0.1.0'");
            } else if (member.key == "description") {
                manifest.description = text;
            } else {
                manifest.license = text;
            }
        }
        for (auto key : {"name", "version"})
            if (!package.find(key))
                return error(package.line, std::string("'") + key + "' is missing in [package]");
        return {};
    }

    Result<void> load_dependencies(const toml::Value* table, std::vector<Dependency>& list) const {
        if (!table)
            return {};
        for (const auto& member : table->members) {
            Dependency dependency{member.key, member.line};
            const std::string quoted = "'" + member.key + "'";
            if (auto reason = check_package_name(member.key); !reason.empty())
                return error(member.line, quoted + " cannot be a package name: " + reason);
            if (member.key == manifest.name)
                return error(member.line, "the package depends on itself");

            if (member.kind == Kind::string) {
                dependency.version = member.string;
                if (!parse_version(dependency.version, 1))
                    return error(member.line,
                                 "'" + dependency.version + "' is not a version such as '0.1'");
            } else if (member.kind == Kind::table) {
                if (auto r = allow(member, "dependency " + quoted,
                                   {"version", "path", "git", "tag", "features"});
                    !r)
                    return r;
                for (const auto& part : member.members) {
                    if (part.key == "features") {
                        if (auto r = expect(part, Kind::array); !r)
                            return r;
                        for (const auto& item : part.items) {
                            if (item.kind != Kind::string)
                                return error(item.line, "'features' must contain strings");
                            dependency.features.push_back(item.string);
                        }
                        continue;
                    }
                    if (auto r = expect(part, Kind::string); !r)
                        return r;
                    if (part.string.empty())
                        return error(part.line, "'" + part.key + "' is empty");
                    (part.key == "version" ? dependency.version
                     : part.key == "path"  ? dependency.path
                     : part.key == "git"   ? dependency.git
                                           : dependency.tag) = part.string;
                }
                if (!dependency.version.empty() + !dependency.path.empty() +
                        !dependency.git.empty() != 1)
                    return error(member.line, "dependency " + quoted +
                                                  " needs one of 'version', 'path' and 'git'");
                if (!dependency.version.empty() && !parse_version(dependency.version, 1))
                    return error(member.line,
                                 "'" + dependency.version + "' is not a version such as '0.1'");
                if (dependency.git.empty() != dependency.tag.empty())
                    return error(member.line,
                                 "'git' and 'tag' must be used together in dependency " + quoted);
            } else {
                return error(member.line, "dependency " + quoted + " must be a version or a table");
            }
            list.push_back(dependency);
        }
        return {};
    }

    Result<void> load_features(const toml::Value* features) {
        if (!features)
            return {};
        for (const auto& member : features->members) {
            // The name becomes a part of a macro.
            for (char c : member.key)
                if (!is_lower(c) && !is_digit(c) && c != '_')
                    return error(member.line, "'" + member.key +
                                                  "' cannot be the name of a feature: only lowercase "
                                                  "letters, digits and underscores are allowed");
            if (auto r = expect(member, Kind::array); !r)
                return r;
            Feature feature{member.key};
            for (const auto& item : member.items) {
                if (item.kind != Kind::string || !features->find(item.string))
                    return error(item.line, "feature '" + member.key +
                                                "' must list names of other features");
                feature.enables.push_back(item.string);
            }
            manifest.features.push_back(std::move(feature));
        }
        return {};
    }

    Result<void> load_targets(const toml::Value* targets) {
        if (!targets)
            return {};
        if (auto r = allow(*targets, "[target]", {"macos", "linux"}); !r)
            return r;
        for (const auto& member : targets->members) {
            if (auto r = expect(member, Kind::table); !r)
                return r;
            const std::string section = "[target." + member.key + "]";
            if (auto r = allow(member, section, {"dependencies"}); !r)
                return r;
            for (const auto& part : member.members) {
                if (auto r = expect(part, Kind::table); !r)
                    return r;
                auto& list = member.key == "macos" ? manifest.macos_dependencies
                                                   : manifest.linux_dependencies;
                if (auto r = load_dependencies(&part, list); !r)
                    return r;
                for (const auto& dependency : list)
                    for (const auto& common : manifest.dependencies)
                        if (common.name == dependency.name)
                            return error(dependency.line, "dependency '" + dependency.name +
                                                              "' is already in [dependencies]");
            }
        }
        return {};
    }

    Result<void> load_profiles(const toml::Value* profiles) {
        if (!profiles)
            return {};
        if (auto r = allow(*profiles, "[profile]", {"debug", "release"}); !r)
            return r;
        for (const auto& member : profiles->members) {
            if (auto r = expect(member, Kind::table); !r)
                return r;
            const std::string section = "[profile." + member.key + "]";
            if (auto r = allow(member, section, {"opt-level", "debug"}); !r)
                return r;
            for (const auto& part : member.members) {
                bool level = part.key == "opt-level";
                if (auto r = expect(part, level ? Kind::integer : Kind::boolean); !r)
                    return r;
                if (level && (part.integer < 0 || part.integer > 3))
                    return error(part.line, "'opt-level' must be from 0 to 3");
                Profile& profile = member.key == "debug" ? manifest.debug_profile
                                                         : manifest.release_profile;
                if (level)
                    profile.opt_level = static_cast<int>(part.integer);
                else
                    profile.debug = part.boolean;
            }
        }
        return {};
    }
};

}  // namespace

Result<Manifest> parse_manifest(std::string_view text, const std::string& file) {
    auto root = toml::parse(text, file);
    if (!root)
        return root.error();
    return Loader(file).load(*root);
}
