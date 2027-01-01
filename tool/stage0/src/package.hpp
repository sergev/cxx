// Packages on disk: the manifest, the source files and the dependencies.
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
    test,            // tests/*.cpp
    example,         // examples/*.cpp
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
    std::vector<Source> sources{};
    // "core-0.1.0" for a package from a repository or from Git, where the directory has a long
    // name that says nothing. Otherwise "".
    std::string label{};
    std::vector<std::string> features{};  // that are enabled, sorted

    bool has(SourceKind kind) const;
};

// Looks for cxx.toml in `dir` and its parents. Returns the directory that has it.
Result<std::string> find_package_root(const std::string& dir);

// What to build from the main package.
struct Goal {
    bool tests = false;     // the tests, or
    std::string example{};  // this example, or if it is empty the program

    // Tests and examples may use [dev-dependencies].
    bool is_dev() const { return tests || !example.empty(); }
};

// Replaces the program of a package by its tests or by an example.
Result<void> use_goal(Package& package, const Goal& goal);

// Loads the package in `dir` and everything it depends on. The requested package is the last.
//
// Selects the versions of packages from the repository, gets their files and updates cxx.lock.
//
// For tests and examples, this includes the packages in [dev-dependencies]. They may depend on
// the requested package. Its sources are then those of the goal instead of src/main.cpp.
//
// `features` are enabled in the requested package, besides the default ones.
Result<std::vector<Package>> load_packages(const std::string& dir, const Goal& goal = {},
                                           const std::vector<std::string>& features = {});
