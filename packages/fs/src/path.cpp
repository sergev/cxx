module fs;

import core;
import text;

namespace fs {

static Str without_last_slashes(Str path) {
    while (path.size() > 1 && text::ends_with(path, "/"))
        path = path.slice(0, path.size() - 1);
    return path;
}

String join(Str directory, Str path) {
    if (directory.is_empty() || is_absolute(path))
        return String(path);
    if (path.is_empty())
        return String(directory);
    return text::concat(directory, text::ends_with(directory, "/") ? Str() : Str("/"), path);
}

Option<Str> parent(Str path) {
    path = without_last_slashes(path);
    if (path.is_empty() || path == "/")
        return core::none;
    auto slash = text::last_position_of(path, "/");
    if (!slash)
        return Str(".");
    return without_last_slashes(path.slice(0, *slash + 1));
}

Str file_name(Str path) {
    path = without_last_slashes(path);
    auto slash = text::last_position_of(path, "/");
    return slash ? path.slice_from(*slash + 1) : path;
}

// The place of the point before the extension.
static Option<usize> find_point(Str name) {
    auto point = text::last_position_of(name, ".");
    if (!point || *point == 0 || name == "..")
        return core::none;
    return point;
}

Str stem(Str path) {
    Str name = file_name(path);
    return name.slice(0, find_point(name).value_or(name.size()));
}

Option<Str> extension(Str path) {
    Str name = file_name(path);
    return find_point(name).map([&](usize point) { return name.slice_from(point + 1); });
}

String normalize(Str path) {
    bool absolute = is_absolute(path);
    String result(absolute ? Str("/") : Str());
    usize removable = 0;  // how many parts ".." can remove
    for (Str part : text::split(path, "/")) {
        if (part.is_empty() || part == ".")
            continue;
        if (part == "..") {
            if (removable > 0) {
                removable--;
                auto slash = text::last_position_of(result, "/");
                result.truncate(slash ? core::max(*slash, usize(absolute)) : 0);
                continue;
            }
            if (absolute)
                continue;  // there is nothing above "/"
        } else {
            removable++;
        }
        if (!result.is_empty() && result != "/")
            result.append("/");
        result.append(part);
    }
    if (result.is_empty())
        result.append(".");
    return result;
}

}  // namespace fs
