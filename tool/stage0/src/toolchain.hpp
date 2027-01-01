// The compiler and the programs that come with it. See docs/toolchain.md.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "manifest.hpp"
#include "result.hpp"

struct Toolchain {
    std::string clang;      // clang++
    std::string scan_deps;  // clang-scan-deps
    std::string ninja;
    std::string version;  // first line of `clang++ --version`, identifies the compiler
    std::string sdk;      // macOS only

    // Flags for every compile command.
    std::vector<std::string> compile_flags(const Profile& profile) const;
    // Flags for the link command. `has_startup` tells whether the program contains the
    // package `sys`, which on Linux takes the place of libc.
    std::vector<std::string> link_flags(bool has_startup) const;
};

// Finds the programs and checks their versions.
Result<Toolchain> find_toolchain();

// The major version in the output of `clang++ --version`. 0 for Apple's compiler, whose
// numbers mean something else, and for other programs.
int clang_major_version(std::string_view text);

// Whether `version`, such as "1.13.2", is at least major.minor.
bool version_at_least(std::string_view version, int major, int minor);
