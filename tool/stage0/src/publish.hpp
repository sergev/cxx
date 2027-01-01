// `cxx publish`
#pragma once

#include <string>

#include "result.hpp"

// Adds the package in `dir` to the repository. Returns a sentence that says what was done.
Result<std::string> publish_package(const std::string& dir);
