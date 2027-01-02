// Writes build.ninja.
export module cxx:ninja;

import core;
import :error;
import :manifest;
import :toolchain;
import :units;

export namespace cxx {

struct Plan {
    String directory{};         // for the results, relative to the main package: "build/debug"
    Profile profile{0, true};
    Vec<String> flags{};        // for all files, besides those of the toolchain
    Vec<String> link_flags{};   // the same for the linker
    Vec<Unit> units{};          // sorted by sort_units
    String program{};           // path of the program to link, "" for a library
    bool only_checks = false;   // find errors, but write no object files
    bool has_startup = false;   // the package `sys` is part of the program
};

// Paths of the results of one file.
String object_path(const Plan& plan, const Unit& unit);
String module_path(const Plan& plan, const Unit& unit);

// How the compiler is called for one file, without the name of the compiler.
Vec<String> compile_arguments(const Plan& plan, const Toolchain& toolchain, usize index);

// The text of build.ninja. All paths are relative to the main package, where Ninja runs.
String generate_ninja(const Plan& plan, const Toolchain& toolchain);

}  // namespace cxx
