// `cxx new`
#pragma once

#include <string>

#include "result.hpp"

// Creates a package in a new directory called `name` inside `dir`.
Result<void> create_package(const std::string& dir, const std::string& name, bool library);
