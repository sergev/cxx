// The files that make up a published package, and their checksum. See docs/repository.md.
#pragma once

#include <string>
#include <vector>

#include "result.hpp"

// The files of the package in `dir`, relative to it and sorted. Leaves out what is never
// published. Fails if there is something that cannot be published.
Result<std::vector<std::string>> package_files(const std::string& dir);

// "sha256:..."
Result<std::string> package_checksum(const std::string& dir);

// Copies the files of a package to `to`, which must not exist, and returns the checksum of what
// was written.
Result<std::string> copy_package(const std::string& from, const std::string& to);
