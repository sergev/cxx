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
