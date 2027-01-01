// cxx-workspace.toml: local packages that are used instead of published ones. See
// docs/repository.md.
#pragma once

#include <map>
#include <string>

#include "result.hpp"

// The directories of all members by the name of the package. Empty if there is no workspace.
// Looks for the file in `dir` and above it.
Result<std::map<std::string, std::string>> find_workspace_members(const std::string& dir);
