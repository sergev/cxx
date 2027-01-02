// Builds programs from the repository for the user: `cxx install`.
export module cxx:install;

import core;
import :error;

export namespace cxx {

// Builds the program of a published package, and puts it into `bin` in ~/.cxx. `package` is a name,
// or a name and a version such as "hello@0.1", which allows newer compatible ones too. Returns a
// message for the user.
Result<String> install_package(Str package);

}  // namespace cxx
