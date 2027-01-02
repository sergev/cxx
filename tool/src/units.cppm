// The source files of a build, with the modules that connect them.
export module cxx:units;

import core;
import :error;
import :package;
import :scan;

export namespace cxx {

struct Unit {
    usize package = 0;  // index in the list of packages
    SourceKind kind = SourceKind::library;
    // Relative to the main package, such as "../shape/src/lib.cppm". Absolute for a package from
    // the workspace or a repository.
    String path{};
    String hash{};        // SHA-256 of the contents and of `flags`
    ModuleInfo module{};  // set after the scan
    // Indexes of the files that provide the imported modules, set by sort_units.
    Vec<usize> dependencies{};
    // Where the results go, without the extension: "shape/area-0123456789abcdef".
    // Set by name_results.
    String result{};
    String shown{};        // the path for messages
    Vec<String> flags{};   // for this file only
    // Options that replace paths in the results. Set by set_path_flags.
    Vec<String> path_flags{};
    // The results are the same in all projects. Set by set_path_flags.
    bool is_portable = false;
    // The directory for the results, if other projects use them too. Otherwise "". See
    // `SharedResults`.
    String place{};
    bool is_done = false;  // the shared results are there, so nothing has to be compiled
};

// Lists the files to compile: everything in the main package, which is the last one, and
// the libraries of the others.
Vec<Unit> list_units(const Vec<Package>& packages);

// Checks that each file belongs to the right module, and imports only its own package and
// the dependencies in its manifest.
Result<void> check_modules(const Vec<Package>& packages, const Vec<Unit>& units);

// Puts each file after those it imports, and sets `dependencies`. The order depends only on
// the contents. `directory` is the main package, for messages.
Result<Vec<Unit>> sort_units(Vec<Unit> units, Str directory);

// Makes the places that panics report short, and the same on every machine. Sets `path_flags` and
// `is_portable`. `units` must be sorted.
void set_path_flags(const Vec<Package>& packages, Vec<Unit>& units);

// Names the results of each file after a hash of everything that affects them: the source,
// the compiler, its flags, and the same for all imported modules. So a file with the right
// name is never out of date. `units` must be sorted and have path flags; `compiler` has the version
// and flags.
void name_results(const Vec<Package>& packages, Vec<Unit>& units, Str compiler);

// The line with the module declaration (`keyword` is "module") or the import of `name`.
// Returns 0 if it is not found.
i32 find_line(Str text, Str keyword, Str name);

}  // namespace cxx
