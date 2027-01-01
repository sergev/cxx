// The build: from the manifest to the finished program.
#pragma once

#include <string>

#include "result.hpp"

struct BuildOptions {
    bool release = false;
    bool tests = false;  // build the tests instead of the program
    bool quiet = false;  // show only errors, and nothing on standard output
};

// Builds the package in `dir`, an absolute path. Returns the absolute path of the program,
// or "" if the package is only a library.
Result<std::string> build(const std::string& dir, const BuildOptions& options);
