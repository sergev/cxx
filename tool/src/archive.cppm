// Unpacks the zip files of a remote repository. Accepts only a strict form of the format, which is
// described in docs/repository.md.
export module cxx:archive;

import core;
import :error;

export namespace cxx {

// Writes the files of a package to `to`, which must not exist. `title` is what the archive is
// called in messages, such as "'io' 0.1.0", and `top` the directory that everything in it must be
// in, such as "io-0.1.0". Checks all names and sizes before it writes anything. After an error, `to`
// may be incomplete.
Result<void> unpack_archive(Span<const u8> data, Str title, Str top, Str to);

// The limits for the archive and for all files in it.
inline constexpr usize archive_limit = usize(32) << 20, unpacked_limit = usize(256) << 20;

}  // namespace cxx
