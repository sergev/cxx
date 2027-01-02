module net;

import core;
import io;
import sys;
import time;

void Socket::set_timeout(core::Option<time::Duration> timeout) {
    // With a timeout, only `wait` may wait.
    if (bool(timeout) != bool(timeout_))
        (void)sys::set_nonblocking(handle(), bool(timeout));
    timeout_ = timeout;
}

io::Result<void> Socket::wait(bool for_writing) const {
    sys::PollItem items[] = {{handle(), !for_writing, for_writing}};
    auto ready = sys::poll(items, core::max(timeout_->to_nanoseconds(), 0));
    if (!ready)
        return io::Error(ready.error());
    if (!*ready)
        return io::Error(sys::Error(io::ErrorKind::timed_out));
    return {};
}

io::Result<Signal> Signal::create() {
    auto pipe = sys::make_pipe();
    if (!pipe)
        return io::Error(pipe.error());
    return Signal(*pipe);
}

Signal::~Signal() {
    for (sys::Handle end : {pipe_.read_end, pipe_.write_end})
        if (end != none_open.read_end)
            (void)sys::close(end);
}

void Signal::set() {
    // Nobody reads it, so the pipe stays ready.
    const core::u8 byte[1] = {};
    core::check(pipe_.write_end != none_open.write_end, "the socket was moved");
    (void)sys::write_to_pipe(pipe_.write_end, byte);
}

io::Result<void> Signal::wait(sys::Handle socket, core::Option<time::Duration> timeout) const {
    sys::PollItem items[] = {{socket, true, false}, {pipe_.read_end, true, false}};
    auto ready = sys::poll(items, timeout ? core::max(timeout->to_nanoseconds(), 0) : -1);
    if (!ready)
        return io::Error(ready.error());
    if (!*ready)
        return io::Error(sys::Error(io::ErrorKind::timed_out));
    if (items[1].can_read)
        return io::Error(sys::Error(io::ErrorKind::canceled));
    return {};
}
