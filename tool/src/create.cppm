// `cxx new`
export module cxx:create;

import core;
import :error;

export namespace cxx {

// Creates a package in a new directory called `name` inside `directory`.
Result<void> create_package(Str directory, Str name, bool library);

}  // namespace cxx
