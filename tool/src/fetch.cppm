// Gets packages from a repository or from Git into ~/.cxx. See docs/repository.md.
export module cxx:fetch;

import core;
import :error;
import :repository;

export namespace cxx {

// Copies a published version into ~/.cxx, unless it is there already, and checks its checksum.
// Returns the directory.
Result<String> fetch_package(Str home, const Repository& repository, Str name,
                             const IndexEntry& entry);

struct Checkout {
    String directory;
    String commit;
};
// Gets the files of a Git tag. If `commit` is not empty, gets that commit, wherever the tag is.
Result<Checkout> fetch_git(Str home, Str name, Str url, Str tag, Str commit);

}  // namespace cxx
