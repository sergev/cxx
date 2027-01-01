#include "version.hpp"

std::string Version::text() const {
    return std::to_string(major) + "." + std::to_string(minor) + "." + std::to_string(patch);
}

std::optional<Version> parse_version(std::string_view text, int min_numbers) {
    Version result;
    int* numbers[] = {&result.major, &result.minor, &result.patch};
    for (int count = 0; count < 3;) {
        std::size_t size = 0;
        int value = 0;
        // At most nine digits, which fit into an int.
        for (; size < text.size() && size < 10 && text[size] >= '0' && text[size] <= '9'; size++)
            value = size < 9 ? value * 10 + (text[size] - '0') : value;
        if (size == 0 || size > 9 || (size > 1 && text[0] == '0'))
            return std::nullopt;
        *numbers[count++] = value;
        text.remove_prefix(size);
        if (text.empty())
            return count >= min_numbers ? std::optional(result) : std::nullopt;
        if (text[0] != '.')
            return std::nullopt;
        text.remove_prefix(1);
    }
    return std::nullopt;
}

bool is_compatible(const Version& a, const Version& b) {
    return a.major == b.major && (a.major != 0 || a.minor == b.minor);
}

bool accepts(const Version& requirement, const Version& version) {
    return version >= requirement && is_compatible(requirement, version);
}
