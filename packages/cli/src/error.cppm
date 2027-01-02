// What is wrong with a command line.
export module cli:error;

import core;
import text;

export namespace cli {

using core::Str, core::usize;
using text::String;

enum class ErrorKind : core::u8 {
    unknown_option,
    missing_value,        // the option needs one
    unexpected_value,     // the option takes none, as in --quiet=yes
    invalid_value,        // of an option or an argument
    missing_argument,
    unexpected_argument,  // there are too many
    missing_command,
    unknown_command,
};

struct Error {
    ErrorKind kind;
    String description;
    Str message() const { return description; }
    Error clone() const { return {kind, description.clone()}; }
};

template <class T> using Result = core::Result<T, Error>;

}  // namespace cli
