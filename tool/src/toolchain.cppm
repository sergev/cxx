// The compiler and the programs that come with it. See docs/toolchain.md.
export module cxx:toolchain;

import core;
import :error;
import :manifest;

export namespace cxx {

struct Toolchain {
    String clang{};      // clang++
    String scan_deps{};  // clang-scan-deps
    String ninja{};
    String version{};    // first line of `clang++ --version`, identifies the compiler
    String sdk{};        // macOS only

    // Flags for every compile command.
    Vec<String> compile_flags(const Profile& profile) const;
    // Flags for the link command. `has_startup` tells whether the program contains the
    // package `sys`, which on Linux takes the place of libc.
    Vec<String> link_flags(bool has_startup) const;
};

// Flags for the compiler and the linker. `sanitizers` has "address", "thread" and "undefined".
Vec<String> sanitizer_flags(const Vec<String>& sanitizers);

// Finds the programs and checks their versions.
Result<Toolchain> find_toolchain();

// The major version in the output of `clang++ --version`. 0 for Apple's compiler, whose
// numbers mean something else, and for other programs.
i32 clang_major_version(Str text);

// Whether `version`, such as "1.13.2", is at least major.minor.
bool version_at_least(Str version, i32 major, i32 minor);

}  // namespace cxx
