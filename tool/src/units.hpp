// The source files of a build, with the modules that connect them.
#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "package.hpp"
#include "result.hpp"
#include "scan.hpp"

struct Unit {
    std::size_t package;  // index in the list of packages
    SourceKind kind;
    std::string path;     // relative to the main package, such as "../text/src/lib.cppm"
    ModuleInfo module{};  // set after the scan
};

// Lists the files to compile: everything in the main package, which is the last one, and
// the libraries of the others.
std::vector<Unit> list_units(const std::vector<Package>& packages);

// Checks that each file belongs to the right module, and imports only its own package and
// the dependencies in its manifest.
Result<void> check_modules(const std::vector<Package>& packages, const std::vector<Unit>& units);

// The line with the module declaration (`keyword` is "module") or the import of `name`.
// Returns 0 if it is not found.
int find_line(std::string_view text, std::string_view keyword, std::string_view name);
