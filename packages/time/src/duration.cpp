module time;

import core;
import fmt;
import text;

using core::u64;

// Writes value / unit with all digits after the point that are not 0.
static void append_decimal(text::String& out, u64 value, u64 unit) {
    fmt::append(out, "{}", value / unit);
    u64 rest = value % unit;
    if (rest == 0)
        return;
    out.push('.');
    while (rest != 0) {
        unit /= 10;
        out.push(static_cast<char>('0' + rest / unit));
        rest %= unit;
    }
}

void time::format_to(fmt::Formatter& out, Duration duration) {
    constexpr u64 second = 1'000'000'000, minute = 60 * second, hour = 60 * minute;
    i64 value = duration.to_nanoseconds();
    u64 rest = value < 0 ? -static_cast<u64>(value) : static_cast<u64>(value);
    text::String text(value < 0 ? core::Str("-") : core::Str());
    if (rest >= hour)
        fmt::append(text, "{}h ", rest / hour);
    if (rest >= minute) {
        fmt::append(text, "{}m ", rest % hour / minute);
        rest %= minute;
        append_decimal(text, rest, second);
        text.append("s");
    } else if (rest >= second || rest == 0) {
        append_decimal(text, rest, second);
        text.append("s");
    } else if (rest >= 1'000'000) {
        append_decimal(text, rest, 1'000'000);
        text.append("ms");
    } else if (rest >= 1000) {
        append_decimal(text, rest, 1000);
        text.append("us");
    } else {
        fmt::append(text, "{}ns", rest);
    }
    out.write(text);
}
