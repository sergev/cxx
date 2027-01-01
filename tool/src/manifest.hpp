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
};

struct Manifest {
    std::string file;
    std::string name{};
    std::string version{};
    std::string description{};
    std::string license{};
    std::vector<Dependency> dependencies{};
    std::vector<Dependency> dev_dependencies{};

    // The first section that is valid but not supported by this version of cxx.
    std::string unsupported{};
    int unsupported_line = 0;

    const Dependency* find_dependency(std::string_view name) const;
};

// Why this cannot be the name of a package, or "" if it can.
std::string check_package_name(std::string_view name);

Result<Manifest> parse_manifest(std::string_view text, const std::string& file);
