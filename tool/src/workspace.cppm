// workspace.toml: local packages that are used instead of published ones. See
// docs/repository.md.
export module cxx:workspace;

import core;
import :error;

export namespace cxx {

// The directories of all members by the name of the package. Empty if there is no workspace.
// Looks for the file in a directory and above it.
Result<Map<String, String>> find_workspace_members(Str directory);

}  // namespace cxx
