module sys;

import core;

using core::Str, core::usize;

// Collects the message, so that it is written in one piece if it is not too long.
struct Output {
    char text[1024];
    usize size = 0;

    void add(Str part) {
        for (char c : part) {
            if (size == sizeof text)
                flush();
            text[size++] = c;
        }
    }

    void add(core::u32 number) {
        char digits[10];
        usize start = sizeof digits;
        do
            digits[--start] = static_cast<char>('0' + number % 10);
        while (number /= 10);
        add(Str(digits + start, sizeof digits - start));
    }

    void flush() {
        core::Span rest = core::bytes_of(Str(text, size));
        while (!rest.is_empty()) {
            auto written = sys::write(sys::standard_error, rest);
            if (!written)
                break;  // there is nobody left to tell
            rest = rest.slice_from(*written);
        }
        size = 0;
    }
};

void sys::report_panic(const Str& message, const core::Location& at) {
    Output output;
    output.add(Str::from_c(at.file));
    output.add(":");
    output.add(at.line);
    output.add(": panic: ");
    output.add(message);
    output.add("\n");
    output.flush();
    abort();
}
