module process;

import core;
import io;
import sys;
import time;

using core::Option, core::usize;
using time::Instant;

namespace process {

Result<Signals> Signals::create(std::initializer_list<Signal> signals, core::Location at) {
    auto stop = sys::make_pipe();
    if (!stop)
        return io::Error(stop.error());
    Signals result(*stop);
    for (Signal signal : signals) {
        auto file = sys::catch_signal(signal, at);
        if (!file)
            return io::Error(file.error());
        if (!*file)
            continue;
        result.is_caught_[static_cast<usize>(signal)] = true;
        result.files_[static_cast<usize>(signal)] = **file;
    }
    return result;
}

Signals::Signals(Signals&& other) : stop_(core::exchange(other.stop_, {none, none})) {
    for (usize i = 0; i < count; i++) {
        is_caught_[i] = core::exchange(other.is_caught_[i], false);
        files_[i] = core::exchange(other.files_[i], none);
    }
}

Signals& Signals::operator=(Signals&& other) {
    Signals old = core::move(other);
    core::swap(stop_, old.stop_);
    for (usize i = 0; i < count; i++) {
        core::swap(is_caught_[i], old.is_caught_[i]);
        core::swap(files_[i], old.files_[i]);
    }
    return *this;
}

Signals::~Signals() {
    for (usize i = 0; i < count; i++)
        if (is_caught_[i])
            sys::release_signal(static_cast<Signal>(i));
    for (sys::Handle end : {stop_.read_end, stop_.write_end})
        if (end != none)
            (void)sys::close(end);
}

Option<Signal> Signals::wait() { return wait_until(core::none); }

Option<Signal> Signals::wait_for(time::Duration limit) {
    return wait_until(Instant::now() + limit);
}

Option<Signal> Signals::wait_until(Option<Instant> end) {
    core::check(stop_.read_end != none, "the Signals were moved");
    for (;;) {
        sys::PollItem items[count + 1];
        for (usize i = 0; i < count; i++)
            items[i] = {files_[i], true, false};
        items[count] = {stop_.read_end, true, false};
        auto rest = end ? core::max((*end - Instant::now()).to_nanoseconds(), 0) : -1;
        auto ready = sys::poll(items, rest);
        core::check(bool(ready), "the system cannot wait for signals");
        if (!*ready || items[count].can_read)
            return core::none;
        for (usize i = 0; i < count; i++) {
            if (!items[i].can_read)
                continue;
            // Another thread may have been faster.
            core::u8 bytes[64];
            bool is_new = false;
            while (sys::read(files_[i], bytes).value_or(0) > 0)
                is_new = true;
            if (is_new)
                return static_cast<Signal>(i);
        }
    }
}

void Signals::shut_down() {
    // Nobody reads it, so the pipe stays ready.
    const core::u8 byte[1] = {};
    core::check(stop_.write_end != none, "the Signals were moved");
    (void)sys::write_to_pipe(stop_.write_end, byte);
}

}  // namespace process
