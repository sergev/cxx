module cxx;

import core;
import text;

namespace cxx {

Option<Version> parse_version(Str text, i32 min_numbers) {
    Version result;
    i32* const numbers[] = {&result.major, &result.minor, &result.patch};
    i32 count = 0;
    for (Str part : text::split(text, ".")) {
        // At most nine digits, which fit into an i32, without a sign or zeros in front.
        if (count == 3 || part.is_empty() || part.size() > 9 || part[0] < '0' || part[0] > '9' ||
            (part[0] == '0' && part.size() > 1))
            return core::none;
        auto number = text::parse<i32>(part);
        if (!number)
            return core::none;
        *numbers[count++] = *number;
    }
    if (count < min_numbers)
        return core::none;
    return result;
}

bool is_compatible(const Version& a, const Version& b) {
    return a.major == b.major && (a.major != 0 || a.minor == b.minor);
}

bool accepts(const Version& requirement, const Version& version) {
    return version >= requirement && is_compatible(requirement, version);
}

}  // namespace cxx
