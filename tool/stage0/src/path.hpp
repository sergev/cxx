// Operations on path names. None of them access the file system.
#pragma once

#include <string>
#include <string_view>

namespace path {

// "a" + "b" -> "a/b"; an absolute second part replaces the first.
std::string join(std::string_view dir, std::string_view name);

// "a/b" -> "a", "a" -> ".", "/a" -> "/"
std::string parent(std::string_view p);

// "a/b.c" -> "b.c"
std::string filename(std::string_view p);

// The way from directory `from` to `to`, both absolute. A ".." in them
// is removed together with the name before it.
std::string relative(std::string_view from, std::string_view to);

}  // namespace path
