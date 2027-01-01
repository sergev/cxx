// The files that make up a published package, and their checksum. See docs/repository.md.
export module cxx:contents;

import core;
import :error;

export namespace cxx {

// The files of the package in a directory, relative to it and sorted. Leaves out what is never
// published. Fails if there is something that cannot be published.
Result<Vec<String>> package_files(Str directory);

// Why a published package cannot contain a file or directory with this relative path, or "" if it
// can.
Str check_published_path(Str path);

// Whether a file at the top is a licence: LICENSE, LICENSE-MIT, COPYING.txt and so on.
bool has_license(const Vec<String>& files);

// "sha256:..."
Result<String> package_checksum(Str directory);

// Copies the files of a package to `to`, which must not exist, and returns the checksum of what
// was written.
Result<String> copy_package(Str from, Str to);

}  // namespace cxx
