// Versions and requirements. The rules are in docs/repository.md.
export module cxx:version;

import core;
import fmt;
import :error;

export namespace cxx {

struct Version {
    i32 major = 0, minor = 0, patch = 0;

    friend constexpr bool operator==(const Version&, const Version&) = default;
    friend constexpr core::Ordering operator<=>(const Version&, const Version&) = default;
};
// As "1.2.3".
inline void format_to(fmt::Formatter& out, const Version& v) {
    out.print("{}.{}.{}", v.major, v.minor, v.patch);
}
inline void hash_to(core::Hasher& hasher, const Version& v) {
    hasher.add(v.major).add(v.minor).add(v.patch);
}

// "1.2.3"; missing numbers are 0. Returns nothing if the text is not a version, or has fewer
// than `min_numbers` numbers.
Option<Version> parse_version(Str text, i32 min_numbers);

// Whether programs written for one of these versions work with the later one.
bool is_compatible(const Version& a, const Version& b);

// Whether a requirement accepts a version.
bool accepts(const Version& requirement, const Version& version);

}  // namespace cxx
