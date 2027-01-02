// Changes the dependencies in cxx.toml: `cxx add`, `cxx remove` and `cxx update`.
// Comments and everything else in the file stay as they are.
export module cxx:dependencies;

import core;
import :error;
import :version;

export namespace cxx {

// The functions below return the new text of a manifest. They fail if it is written in a way that
// they cannot change. `file` is only for messages.

// Adds a dependency: in alphabetical order if the others are, and otherwise as the last one.
Result<String> add_dependency(Str text, Str file, Str name, Str version, bool is_dev);
// Removes a package from all sections.
Result<String> remove_dependency(Str text, Str file, Str name);
// Changes the version of a package in all sections that ask for one.
Result<String> change_requirement(Str text, Str file, Str name, Str version);

// The usual way to ask for a version or a later one: "0.1" for 0.1.0, and "0.1.2".
String requirement_text(const Version& version);

// These change the manifest of the package in `directory` and return messages for the user.
// `packages` are names, for `add_packages` also with a version: "io@0.1".
Result<Vec<String>> add_packages(Str directory, const Vec<String>& packages, bool is_dev);
Result<Vec<String>> remove_packages(Str directory, const Vec<String>& packages);
// Asks for the newest compatible versions, of all dependencies if `packages` is empty.
Result<Vec<String>> update_packages(Str directory, const Vec<String>& packages);

}  // namespace cxx
