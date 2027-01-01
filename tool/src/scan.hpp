// Finds out which modules a source file provides and imports, using clang-scan-deps.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "result.hpp"
#include "toolchain.hpp"

struct ModuleInfo {
    std::string provides{};            // "greet", "greet:parse", or "" if none
    std::vector<std::string> imports{};  // an implementation file also "imports" its module
};

struct Scanned {
    std::string output;  // the object file, which identifies the source file
    ModuleInfo module;
};

// Reads the output of `clang-scan-deps -format=p1689`.
Result<std::vector<Scanned>> parse_scan(std::string_view text);

struct ScanFile {
    std::string path;                  // relative to `dir`
    std::vector<std::string> flags{};  // besides those for every file
};

// Scans source files. The results are in the order of `files`.
// `database` is the compilation database to write for the scanner.
Result<std::vector<ModuleInfo>> scan(const Toolchain& toolchain, const std::string& dir,
                                     const std::vector<ScanFile>& files,
                                     const std::string& database);
