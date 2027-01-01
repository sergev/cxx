// The manifest, cxx.toml. Its contents are described in docs/manifest.md.
export module cxx:manifest;

import core;
import toml;
import :error;

export namespace cxx {

struct Dependency {
    String name{};
    i32 line = 0;
    // Exactly one of these three is set.
    String version{};
    String path{};
    String git{};
    String tag{};             // with git
    Vec<String> features{};   // to enable in that package
};

struct Feature {
    String name{};
    Vec<String> enables{};  // other features of the package
};

// How to compile.
struct Profile {
    i32 opt_level;
    bool debug;  // with information for a debugger
};

struct Manifest {
    String file{};
    String name{};
    String version{};
    String description{};
    String license{};
    Vec<Dependency> dependencies{};
    Vec<Dependency> macos_dependencies{};  // from [target.macos.dependencies]
    Vec<Dependency> linux_dependencies{};
    Vec<Dependency> dev_dependencies{};
    Vec<Feature> features{};
    Profile debug_profile{0, true};
    Profile release_profile{3, false};

    Option<const Feature&> find_feature(Str name) const;

    // The dependencies that count on this system, and for tests also those in
    // [dev-dependencies].
    Vec<const Dependency*> active_dependencies(bool for_tests = false) const;
    Option<const Dependency&> find_dependency(Str name, bool for_tests = false) const;
};

// Why this cannot be the name of a package, or "" if it can.
Str check_package_name(Str name);

Result<Manifest> parse_manifest(Str text, Str file);
// Reads the file cxx.toml in a directory.
Result<Manifest> load_manifest(Str directory);

// The same as toml::parse, with the file in the error.
Result<toml::Value> parse_toml(Str text, Str file);

}  // namespace cxx
