// Writes build.ninja.
#pragma once

#include <string>
#include <vector>

#include "toolchain.hpp"
#include "units.hpp"

struct Plan {
    std::string directory;     // for the results, relative to the main package: "build/debug"
    Profile profile{0, true};
    std::vector<std::string> flags{};  // for all files, besides those of the toolchain
    std::vector<Unit> units{};  // sorted by sort_units
    std::string program{};     // path of the program to link, "" for a library
    bool has_startup = false;  // the package `sys` is part of the program
};

// Paths of the results of one file.
std::string object_path(const Plan& plan, const Unit& unit);
std::string module_path(const Plan& plan, const Unit& unit);

// The text of build.ninja. All paths are relative to the main package, where Ninja runs.
std::string generate_ninja(const Plan& plan, const Toolchain& toolchain);
