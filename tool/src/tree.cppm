// Shows which packages a build uses, and why: `cxx tree`.
export module cxx:tree;

import core;
import :error;
import :package;

export namespace cxx {

// What each package uses. `packages` come from load_packages, with the main package as the last.
// Where a package is shown again, what it uses is left out.
String format_tree(const Vec<Package>& packages);

// The other way round: who needs the package `name`, and which version they ask for. "" if there is
// no such package.
String format_users(const Vec<Package>& packages, Str name);

}  // namespace cxx
