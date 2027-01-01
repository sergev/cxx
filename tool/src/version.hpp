// Versions and requirements. The rules are in docs/repository.md.
#pragma once

#include <compare>
#include <optional>
#include <string>
#include <string_view>

struct Version {
    int major = 0, minor = 0, patch = 0;

    auto operator<=>(const Version&) const = default;
    std::string text() const;
};

// "1.2.3"; missing numbers are 0. Returns nothing if the text is not a version, or has fewer
// than `min_numbers` numbers.
std::optional<Version> parse_version(std::string_view text, int min_numbers);

// Whether programs written for one of these versions work with the later one.
bool is_compatible(const Version& a, const Version& b);

// Whether a requirement accepts a version.
bool accepts(const Version& requirement, const Version& version);
