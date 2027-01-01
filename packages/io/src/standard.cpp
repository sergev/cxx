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
        (void)stdout().flush();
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
        (void)io::stdout().flush();
        sys::report_panic(message, at);
    });
}

StandardStreams::~StandardStreams() {
    (void)io::stdout().flush();
    io::stdout().set_mode(io::BufferedWriter::Mode::direct);
}
