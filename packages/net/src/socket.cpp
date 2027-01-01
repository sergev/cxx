module net;

import core;
import io;
import sys;
import time;

void Socket::set_timeout(core::Option<time::Duration> timeout) {
    timeout_ = timeout;
    // With a timeout, only `wait` may wait.
    (void)sys::set_nonblocking(handle(), bool(timeout));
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
