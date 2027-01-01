// Gets packages from a repository or from Git into ~/.cxx. See docs/repository.md.
#pragma once

#include <string>

#include "repository.hpp"
#include "result.hpp"

// Copies a published version into ~/.cxx, unless it is there already, and checks its checksum.
// Returns the directory.
Result<std::string> fetch_package(const std::string& home, const Repository& repository,
                                  const std::string& name, const IndexEntry& entry);

struct Checkout {
    std::string dir;
    std::string commit;
};
// Gets the files of a Git tag. If `commit` is not empty, gets that commit, wherever the tag is.
Result<Checkout> fetch_git(const std::string& home, const std::string& name, const std::string& url,
                           const std::string& tag, const std::string& commit);
