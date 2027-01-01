// The manifest, cxx.toml. Its contents are described in docs/manifest.md.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "result.hpp"

struct Dependency {
    std::string name;
    int line = 0;
    // Exactly one of these three is set.
    std::string version{};
    std::string path{};
    std::string git{};
    std::string tag{};  // with git
    std::vector<std::string> features{};  // to enable in that package
};

struct Feature {
    std::string name;
    std::vector<std::string> enables{};  // other features of the package
};

// How to compile.
struct Profile {
    int opt_level;
    bool debug;  // with information for a debugger
};

struct Manifest {
    std::string file;
    std::string name{};
    std::string version{};
    std::string description{};
    std::string license{};
    std::vector<Dependency> dependencies{};
    std::vector<Dependency> macos_dependencies{};  // from [target.macos.dependencies]
    std::vector<Dependency> linux_dependencies{};
    std::vector<Dependency> dev_dependencies{};
    std::vector<Feature> features{};
    Profile debug_profile{0, true};
    Profile release_profile{3, false};

    const Feature* find_feature(std::string_view name) const;

    // The dependencies that count on this system.
    std::vector<Dependency> active_dependencies() const;

    // Looks in the active dependencies, and for tests also in [dev-dependencies].
    const Dependency* find_dependency(std::string_view name, bool for_tests = false) const;
};

// Why this cannot be the name of a package, or "" if it can.
std::string check_package_name(std::string_view name);

Result<Manifest> parse_manifest(std::string_view text, const std::string& file);
