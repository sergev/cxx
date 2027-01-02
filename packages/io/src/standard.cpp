module io;

import core;
import sys;
import text;

namespace io {

// The streams are never destroyed, since destructors of other objects may still use them.
template <class T> union Permanent {
    T value;
    template <class... Args>
    explicit Permanent(Args&&... args) : value(core::forward<Args>(args)...) {}
    ~Permanent() {}
};

// Input that first shows the output.
class InputReader : public HandleReader {
public:
    using HandleReader::HandleReader;
    Result<usize> read(Span<u8> buffer) override {
        {
            OutputLock lock;
            (void)stdout().flush();
        }
        return HandleReader::read(buffer);
    }
};

BufferedReader& stdin() {
    static Permanent<InputReader> source(sys::standard_input);
    static Permanent<BufferedReader> stream(source.value);
    return stream.value;
}

BufferedWriter& stdout() {
    using Mode = BufferedWriter::Mode;
    static Permanent<HandleWriter> target(sys::standard_output);
    static Permanent<BufferedWriter> stream(
        target.value, sys::is_terminal(sys::standard_output) ? Mode::lines : Mode::blocks);
    return stream.value;
}

core::Option<TerminalSize> terminal_size() {
    for (sys::Handle file : {sys::standard_output, sys::standard_error, sys::standard_input})
        if (auto size = sys::terminal_size(file))
            return size;
    return core::none;
}

// A lock that remembers its thread: a function that formats a value for `println` may print
// something itself.
static constinit sys::Lock output_lock;
static constinit core::u32 output_owner = 0;  // the thread that has the lock, or 0
static constinit usize output_depth = 0;      // how often it has it

static bool has_output_lock() {
    return __atomic_load_n(&output_owner, __ATOMIC_RELAXED) == sys::thread_id();
}

static void take_output_lock() {
    __atomic_store_n(&output_owner, sys::thread_id(), __ATOMIC_RELAXED);
}

OutputLock::OutputLock() {
    if (!has_output_lock()) {
        output_lock.lock();
        take_output_lock();
    }
    output_depth++;
}

OutputLock::~OutputLock() {
    if (--output_depth == 0) {
        __atomic_store_n(&output_owner, 0, __ATOMIC_RELAXED);
        output_lock.unlock();
    }
}

// Before a panic. If another thread is just printing, it might wait for this one, so do not wait
// for the lock.
static void flush_before_panic() {
    if (has_output_lock()) {
        (void)stdout().flush();
    } else if (output_lock.try_lock()) {
        take_output_lock();
        (void)stdout().flush();
        __atomic_store_n(&output_owner, 0, __ATOMIC_RELAXED);
        output_lock.unlock();
    }
}

Writer& stderr() {
    static Permanent<HandleWriter> stream(sys::standard_error);
    return stream.value;
}

}  // namespace io

void write_error_text(core::Str text) {
    (void)io::stderr().write_text(text);
}

StandardStreams::StandardStreams() {
    core::set_panic_handler([](const core::Str& message, const core::Location& at) {
        io::flush_before_panic();
        sys::report_panic(message, at);
    });
}

StandardStreams::~StandardStreams() {
    io::OutputLock lock;
    (void)io::stdout().flush();
    io::stdout().set_mode(io::BufferedWriter::Mode::direct);
}
