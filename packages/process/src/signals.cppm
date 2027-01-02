// What the system or a person wants this program to do.
export module process:signals;

import core;
import io;
import sys;
import time;

export namespace process {

using io::Result;
using sys::Signal;

// Waits for signals, such as that of Ctrl-C, which would otherwise end the program at once.
//
//     using process::Signal;
//     auto signals = *process::Signals::create({Signal::interrupt, Signal::terminate});
//     signals.wait();
//     // Save the work, and end.
//
// Each signal can be in only one object of this type at a time. The destructor makes the signals do
// again what they did before.
class [[nodiscard]] Signals {
public:
    // Panics if another object has one of the signals.
    //
    // If whoever started this program wants a signal to be ignored, as `nohup` does, it stays
    // ignored and never comes.
    static Result<Signals> create(std::initializer_list<Signal> signals,
                                  core::Location at = core::Location::here());
    Signals(Signals&& other);
    Signals& operator=(Signals&& other);
    ~Signals();

    // Waits for the next signal, also if it came before this call. If the same one comes several
    // times before, this counts once. Returns nothing after `shut_down`.
    core::Option<Signal> wait();
    // Waits at most so long. Returns nothing then, too.
    core::Option<Signal> wait_for(time::Duration limit);
    // Does not wait.
    core::Option<Signal> try_wait() { return wait_for(time::Duration()); }

    // From now on, `wait` returns nothing. Another thread may call this while one waits.
    void shut_down();

private:
    static constexpr core::usize count = 4;
    static constexpr sys::Handle none{-1};

    explicit Signals(sys::Pipe stop) : stop_(stop) {}
    core::Option<Signal> wait_until(core::Option<time::Instant> end);

    bool is_caught_[count] = {};
    sys::Handle files_[count] = {none, none, none, none};
    sys::Pipe stop_;
};

// What a program should return if it ends because of this signal: 128 plus its number, as in a
// shell.
inline core::i32 shell_code(Signal signal) { return 128 + sys::signal_number(signal); }

}  // namespace process
