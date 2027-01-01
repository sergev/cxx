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
    std::string hash{};   // SHA-256 of the contents and of `flags`
    ModuleInfo module{};  // set after the scan
    // Indexes of the files that provide the imported modules, set by sort_units.
    std::vector<std::size_t> dependencies{};
    // Where the results go, without the extension: "shape/area-0123456789abcdef".
    // Set by name_results.
    std::string result{};
    std::string shown{};               // the path for messages
    std::vector<std::string> flags{};  // for this file only
};

// Lists the files to compile: everything in the main package, which is the last one, and
// the libraries of the others.
std::vector<Unit> list_units(const std::vector<Package>& packages);

// Checks that each file belongs to the right module, and imports only its own package and
// the dependencies in its manifest.
Result<void> check_modules(const std::vector<Package>& packages, const std::vector<Unit>& units);

// Puts each file after those it imports, and sets `dependencies`. The order depends only on
// the contents. `dir` is the main package, for messages.
Result<std::vector<Unit>> sort_units(const std::vector<Unit>& units, const std::string& dir);

// Names the results of each file after a hash of everything that affects them: the source,
// the compiler, its flags, and the same for all imported modules. So a file with the right
// name is never out of date. `units` must be sorted; `compiler` has the version and flags.
void name_results(const std::vector<Package>& packages, std::vector<Unit>& units,
                  const std::string& compiler);

// The line with the module declaration (`keyword` is "module") or the import of `name`.
// Returns 0 if it is not found.
int find_line(std::string_view text, std::string_view keyword, std::string_view name);
