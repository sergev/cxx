// The standard streams.
export module io:standard;

import core;
import fmt;
import sys;
import text;
import :error;
import :stream;
import :buffered;

export namespace io {

// Standard input. Reading from it first writes what is waiting for standard output, so that a
// question appears before the program waits for the answer.
BufferedReader& stdin();
// Standard output. On a terminal, each line is written at once; otherwise, when the buffer is
// full. The rest is written at the end of the program, and also before a panic.
//
// Several threads may use `print` and `println` at once. Each call then writes its text in one
// piece. A thread that uses the stream itself while others print must keep an OutputLock.
BufferedWriter& stdout();
// Standard error, without a buffer.
Writer& stderr();

using sys::TerminalSize;
// How many `columns` and `rows` the window of the terminal has. Nothing if neither standard output
// nor standard error or standard input is a terminal. A person can change it at any time.
core::Option<TerminalSize> terminal_size();

// As long as this exists, only the current thread can print to standard output. So several lines
// stay together. A thread may have more than one.
class [[nodiscard]] OutputLock {
public:
    OutputLock();
    OutputLock(const OutputLock&) = delete;
    ~OutputLock();
};

}  // namespace io

void write_error_text(core::Str text);

export namespace io {

// Write formatted text to standard output. See the package `fmt`. Errors are ignored; a program
// that must know about them uses `stdout().print` and `stdout().flush`.
template <fmt::Formattable... Args>
void print(fmt::Format<core::Identity<Args>...> format, const Args&... args) {
    OutputLock lock;
    (void)stdout().print(format, args...);
}
template <fmt::Formattable... Args>
void println(fmt::Format<core::Identity<Args>...> format, const Args&... args) {
    OutputLock lock;
    (void)stdout().print(format, args...);
    (void)stdout().write_text("\n");
}
inline void println() {
    OutputLock lock;
    (void)stdout().write_text("\n");
}

// The same for standard error. Each call writes its text in one piece.
template <fmt::Formattable... Args>
void eprint(fmt::Format<core::Identity<Args>...> format, const Args&... args) {
    write_error_text(fmt::format(format, args...));
}
template <fmt::Formattable... Args>
void eprintln(fmt::Format<core::Identity<Args>...> format, const Args&... args) {
    String text = fmt::format(format, args...);
    text.push('\n');
    write_error_text(text);
}

}  // namespace io

// Writes the rest of standard output at the end of the program. This object is created before
// the global variables of every file that imports `io`, so it is destroyed after them.
struct StandardStreams {
    StandardStreams();
    ~StandardStreams();
};
[[maybe_unused]] static const StandardStreams standard_streams;
