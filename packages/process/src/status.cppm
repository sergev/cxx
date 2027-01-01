// How a program ended.
export module process:status;

import core;
import fmt;
import sys;

export namespace process {

using core::i32, core::Option;

class Status {
public:
    constexpr explicit Status(sys::ExitStatus status) : status_(status) {}

    // Whether it ended by itself with status 0.
    constexpr bool is_success() const { return status_.signal == 0 && status_.code == 0; }
    // The exit status from 0 to 255, if the program ended by itself.
    constexpr Option<i32> code() const {
        return status_.signal ? Option<i32>() : Option<i32>(status_.code);
    }
    // The number of the signal that killed it, if one did.
    constexpr Option<i32> signal() const {
        return status_.signal ? Option<i32>(status_.signal) : Option<i32>();
    }
    // One number for both, as in a shell: the exit status, or 128 plus the signal. A program
    // that runs another one for the user usually returns this.
    constexpr i32 shell_code() const {
        return status_.signal ? 128 + status_.signal : status_.code;
    }

private:
    sys::ExitStatus status_;
};

inline void format_to(fmt::Formatter& out, const Status& status) {
    if (auto signal = status.signal())
        out.print("signal {}", *signal);
    else
        out.print("exit status {}", *status.code());
}

}  // namespace process
