// Nothing here is exported. What TCP and UDP have in common.
export module net:socket;

import core;
import io;
import sys;
import time;
import :address;

// An open socket, which is closed by the destructor.
class Socket {
public:
    explicit Socket(sys::Handle handle) : handle_(handle) {}
    Socket(Socket&& other)
        : handle_(core::exchange(other.handle_, none_open)), timeout_(other.timeout_) {}
    Socket& operator=(Socket&& other) {
        core::swap(handle_, other.handle_);
        core::swap(timeout_, other.timeout_);
        return *this;
    }
    ~Socket() {
        if (handle_ != none_open)
            (void)sys::close(handle_);
    }

    sys::Handle handle() const {
        core::check(handle_ != none_open, "the socket was moved");
        return handle_;
    }

    void set_timeout(core::Option<time::Duration> timeout);

    // Calls a function of `sys` that reads or writes, and lets it wait at most for the timeout.
    template <class F>
    auto run(bool for_writing, F&& function) const -> io::Result<typename decltype(function())::Value> {
        for (;;) {
            if (timeout_)
                if (auto r = wait(for_writing); !r)
                    return r.error();
            auto result = function();
            if (result)
                return *result;
            // What was ready may be gone, for example if another thread has read it.
            if (!timeout_ || result.error() != io::ErrorKind::would_block)
                return io::Error(result.error());
        }
    }

private:
    io::Result<void> wait(bool for_writing) const;

    static constexpr sys::Handle none_open{-1};
    sys::Handle handle_;
    core::Option<time::Duration> timeout_;
};

// Something to wait for together with a socket, which another thread can make ready.
class Signal {
public:
    static io::Result<Signal> create();
    Signal(Signal&& other) : pipe_(core::exchange(other.pipe_, none_open)) {}
    Signal& operator=(Signal&& other) {
        core::swap(pipe_, other.pipe_);
        return *this;
    }
    ~Signal();

    // From now on it is ready forever.
    void set();
    // Waits until a socket can be read. Fails with "canceled" if the signal is set.
    io::Result<void> wait(sys::Handle socket, core::Option<time::Duration> timeout) const;

private:
    static constexpr sys::Pipe none_open{{-1}, {-1}};
    explicit Signal(sys::Pipe pipe) : pipe_(pipe) {}
    sys::Pipe pipe_;
};

// Passes on the result of a function of `sys`.
template <class T>
io::Result<T> convert(const sys::Result<T>& result) {
    if (!result)
        return io::Error(result.error());
    if constexpr (core::Void<T>)
        return {};
    else
        return *result;
}
