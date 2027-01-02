// What is wrong with a pattern.
export module regex:error;

import core;

export namespace regex {

using core::Str, core::usize;

struct Error {
    usize position;  // in the pattern, in bytes
    Str description;
    constexpr Str message() const { return description; }
};

template <class T> using Result = core::Result<T, Error>;

}  // namespace regex
