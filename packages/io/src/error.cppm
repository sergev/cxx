// Why reading or writing failed.
export module io:error;

import core;
import sys;

export namespace io {

using core::Span, core::Str, core::u8, core::usize;
using sys::ErrorKind;

// Either an error of the system, or a problem with the contents.
class Error {
public:
    constexpr Error(sys::Error error) : system_(error) {}
    static constexpr Error unexpected_end() { return Error(Reason::unexpected_end); }
    static constexpr Error invalid_text() { return Error(Reason::invalid_text); }
    static constexpr Error too_long() { return Error(Reason::too_long); }
    static constexpr Error invalid_data() { return Error(Reason::invalid_data); }

    // Whether it is this error of the system.
    constexpr bool is(ErrorKind kind) const {
        return reason_ == Reason::system && system_.kind() == kind;
    }
    // The data ended earlier than expected.
    constexpr bool is_unexpected_end() const { return reason_ == Reason::unexpected_end; }
    // The data should be text, but is not valid UTF-8.
    constexpr bool is_invalid_text() const { return reason_ == Reason::invalid_text; }
    // A line is longer than the limit.
    constexpr bool is_too_long() const { return reason_ == Reason::too_long; }
    // The data break the rules of their format. Whoever reads the format knows more about it.
    constexpr bool is_invalid_data() const { return reason_ == Reason::invalid_data; }

    // A few words, such as "file not found".
    inline Str message() const {
        switch (reason_) {
        case Reason::system: return system_.message();
        case Reason::unexpected_end: return "unexpected end of the data";
        case Reason::invalid_text: return "the text is not valid UTF-8";
        case Reason::too_long: return "the line is too long";
        case Reason::invalid_data: return "the data are not valid";
        }
        return "unknown error";
    }

private:
    enum class Reason : u8 { system, unexpected_end, invalid_text, too_long, invalid_data };
    constexpr explicit Error(Reason reason) : system_(ErrorKind::other), reason_(reason) {}

    sys::Error system_;
    Reason reason_ = Reason::system;
};

template <class T> using Result = core::Result<T, Error>;

}  // namespace io
