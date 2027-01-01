// The text of paths. Nothing here looks at the disk.
export module fs:path;

import core;
import text;

export namespace fs {

using core::Option, core::Str, core::usize;
using text::String;

inline bool is_absolute(Str path) { return text::starts_with(path, "/"); }

// "a" and "b" give "a/b". If the second path is absolute, the result is just that one.
String join(Str directory, Str path);

// Where the file or directory is: "a/b" gives "a", "/a" gives "/", and "a" gives ".". Nothing
// for "/" and for an empty path.
Option<Str> parent(Str path);
// The last part: "a/b.txt" gives "b.txt". Empty for "/".
Str file_name(Str path);
// The file name up to the last point: "a/b.tar.gz" gives "b.tar".
Str stem(Str path);
// The file name after the last point: "a/b.tar.gz" gives "gz". Nothing for names without a
// point, and for those that only start with one, such as ".profile".
Option<Str> extension(Str path);

// Removes "." and repeated "/", and takes ".." together with the part before it. An empty path
// gives ".". If that part is a symbolic link, the result may mean another file; `real_path`
// takes care of links.
String normalize(Str path);

// How to get from one directory to another place: from "/a/b" to "/a/c/d" it is "../c/d". Both
// must be absolute, or both relative to the same directory. What `normalize` says about links
// counts here too.
String relative_path(Str from, Str to);

}  // namespace fs
