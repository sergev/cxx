// Directories.
export module fs:directory;

import core;
import sys;
import collections;
import text;
import io;
import :path;
import :file;

export namespace fs {

// Something in a directory.
struct Entry {
    String name;
    FileKind kind;  // `link` for a symbolic link, wherever it leads
};

// Everything in a directory, sorted by name. Includes names that start with a point.
Result<Vec<Entry>> list(Str directory);
// The same with everything in the directories below. The names are paths relative to
// `directory`. Each directory comes before its contents. Does not follow symbolic links.
Result<Vec<Entry>> list_tree(Str directory);

// Fails if anything with that name exists, or if the directory above is missing.
Result<void> make_directory(Str path);
// Creates missing directories above, too. Succeeds if the directory exists.
Result<void> make_directories(Str path);

// The directory must be empty.
Result<void> remove_directory(Str path);
// Removes a directory with everything in it, or a file. Does not follow symbolic links.
// Succeeds if there is nothing with that name.
Result<void> remove_tree(Str path);

}  // namespace fs
