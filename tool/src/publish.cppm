// `cxx publish`
export module cxx:publish;

import core;
import :error;

export namespace cxx {

// Adds the package in a directory to the repository. Returns a sentence that says what was done.
Result<String> publish_package(Str directory);

}  // namespace cxx
