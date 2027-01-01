// Why reading or writing failed.
export module io:error;

import core;
import fmt;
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

    // Whether it is this error of the system.
    constexpr bool is(ErrorKind kind) const {
        return reason_ == Reason::system && system_.kind() == kind;
    }
    // The data ended earlier than expected.
    constexpr bool is_unexpected_end() const { return reason_ == Reason::unexpected_end; }
    // The data should be text, but is not valid UTF-8.
    constexpr bool is_invalid_text() const { return reason_ == Reason::invalid_text; }

    // A few words, such as "file not found".
    inline Str message() const {
        switch (reason_) {
        case Reason::system: return system_.message();
        case Reason::unexpected_end: return "unexpected end of the data";
        case Reason::invalid_text: return "the text is not valid UTF-8";
        }
        return "unknown error";
    }

private:
    enum class Reason : u8 { system, unexpected_end, invalid_text };
    constexpr explicit Error(Reason reason) : system_(ErrorKind::other), reason_(reason) {}

    sys::Error system_;
    Reason reason_ = Reason::system;
};

inline void format_to(fmt::Formatter& out, const Error& error) {
    out.write(error.message());
}

template <class T> using Result = core::Result<T, Error>;

}  // namespace io
