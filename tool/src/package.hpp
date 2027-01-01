// Packages on disk: the manifest, the source files and the path dependencies.
#pragma once

#include <string>
#include <vector>

#include "manifest.hpp"
#include "result.hpp"

enum class SourceKind {
    library,         // src/lib.cppm
    program,         // src/main.cpp
    partition,       // other .cppm
    implementation,  // other .cpp
};

struct Source {
    SourceKind kind;
    std::string path;  // relative to the package, such as "src/lib.cppm"
};

// Finds the source files of the package in `dir`, sorted by path.
Result<std::vector<Source>> find_sources(const std::string& dir);

struct Package {
    std::string dir;  // absolute
    Manifest manifest;
    std::vector<Source> sources;

    bool has(SourceKind kind) const;
};

// Looks for cxx.toml in `dir` and its parents. Returns the directory that has it.
Result<std::string> find_package_root(const std::string& dir);

// Loads the package in `dir` and everything it depends on. Each package comes after its
// dependencies, so the requested one is the last.
Result<std::vector<Package>> load_packages(const std::string& dir);
