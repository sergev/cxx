#include "manifest.hpp"

#include <algorithm>
#include <initializer_list>

#include "toml.hpp"

using toml::Kind;

static bool is_digit(char c) { return c >= '0' && c <= '9'; }
static bool is_lower(char c) { return c >= 'a' && c <= 'z'; }

const Dependency* Manifest::find_dependency(std::string_view wanted, bool for_tests) const {
    for (const auto& dependency : dependencies)
        if (dependency.name == wanted)
            return &dependency;
    if (for_tests)
        for (const auto& dependency : dev_dependencies)
            if (dependency.name == wanted)
                return &dependency;
    return nullptr;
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

// One to three numbers separated by dots, without leading zeros.
static bool is_version(std::string_view text, int min_numbers) {
    int numbers = 0;
    for (;;) {
        std::size_t n = 0;
        while (n < text.size() && is_digit(text[n]))
            n++;
        if (n == 0 || n > 9 || (n > 1 && text[0] == '0'))
            return false;
        numbers++;
        text.remove_prefix(n);
        if (text.empty())
            return numbers >= min_numbers && numbers <= 3;
        if (text[0] != '.')
            return false;
        text.remove_prefix(1);
    }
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
                       check_features(root.find("features")), check_targets(root.find("target")),
                       check_profiles(root.find("profile"))})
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

    void not_supported(int line, const std::string& section) {
        if (manifest.unsupported.empty()) {
            manifest.unsupported = section;
            manifest.unsupported_line = line;
        }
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
                if (!is_version(text, 3))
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
                if (!is_version(dependency.version, 1))
                    return error(member.line,
                                 "'" + dependency.version + "' is not a version such as '0.1'");
            } else if (member.kind == Kind::table) {
                if (auto r = allow(member, "dependency " + quoted, {"path", "git", "tag"}); !r)
                    return r;
                for (const auto& part : member.members) {
                    if (auto r = expect(part, Kind::string); !r)
                        return r;
                    if (part.string.empty())
                        return error(part.line, "'" + part.key + "' is empty");
                    (part.key == "path"  ? dependency.path
                     : part.key == "git" ? dependency.git
                                         : dependency.tag) = part.string;
                }
                if (dependency.path.empty() == dependency.git.empty())
                    return error(member.line,
                                 "dependency " + quoted + " needs either 'path' or 'git'");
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

    Result<void> check_features(const toml::Value* features) {
        if (!features)
            return {};
        for (const auto& member : features->members) {
            if (auto r = expect(member, Kind::array); !r)
                return r;
            for (const auto& item : member.items)
                if (item.kind != Kind::string || !features->find(item.string))
                    return error(item.line, "feature '" + member.key +
                                                "' must list names of other features");
        }
        not_supported(features->line, "[features]");
        return {};
    }

    Result<void> check_targets(const toml::Value* targets) {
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
                std::vector<Dependency> list;
                if (auto r = load_dependencies(&part, list); !r)
                    return r;
            }
            not_supported(member.line, section);
        }
        return {};
    }

    Result<void> check_profiles(const toml::Value* profiles) {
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
            }
            not_supported(member.line, section);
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
