// Finds out which modules a source file provides and imports, using clang-scan-deps.
export module cxx:scan;

import core;
import :error;
import :toolchain;

export namespace cxx {

struct ModuleInfo {
    String provides{};      // "greet", "greet:parse", or "" if none
    Vec<String> imports{};  // an implementation file also "imports" its module
};

struct Scanned {
    String output;  // the object file, which identifies the source file
    ModuleInfo module;
};

// Reads the output of `clang-scan-deps -format=p1689`.
Result<Vec<Scanned>> parse_scan(Str text);

struct ScanFile {
    Str path;  // relative to the directory of the scan
    Span<const String> flags{};  // besides those for every file
};

// Scans source files. The results are in the order of `files`. `database` is the compilation
// database to write for the scanner.
Result<Vec<ModuleInfo>> scan(const Toolchain& toolchain, Str directory, const Vec<ScanFile>& files,
                             Str database);

}  // namespace cxx
