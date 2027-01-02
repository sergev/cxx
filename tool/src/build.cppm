// The build: from the manifest to the finished program.
export module cxx:build;

import core;
import :error;
import :package;

export namespace cxx {

struct BuildOptions {
    bool release = false;
    Goal goal{};
    Vec<String> features{};  // to enable in the package itself
    Vec<String> sanitizers{};
    bool quiet = false;      // show only errors, and nothing on standard output
};

// Builds the package in a directory, an absolute path. Returns the absolute path of the program,
// or "" if the package is only a library.
Result<String> build(Str directory, const BuildOptions& options);

// Removes the results of all builds of the package. Waits for those that are running.
Result<void> clean(Str directory);

}  // namespace cxx
