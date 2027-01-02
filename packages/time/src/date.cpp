module time;

import core;
import fmt;
import text;

using text::ParseError, text::ParseErrorKind;

namespace time {

Str name(Weekday day) {
    switch (day) {
    case Weekday::monday: return "Monday";
    case Weekday::tuesday: return "Tuesday";
    case Weekday::wednesday: return "Wednesday";
    case Weekday::thursday: return "Thursday";
    case Weekday::friday: return "Friday";
    case Weekday::saturday: return "Saturday";
    case Weekday::sunday: return "Sunday";
    }
    return "?";
}

// Takes exactly `count` digits from the start of the text. Returns -1 if they are not there.
static i32 take_digits(Str& text, core::usize count) {
    if (text.size() < count)
        return -1;
    i32 result = 0;
    for (char c : text.slice(0, count)) {
        if (c < '0' || c > '9')
            return -1;
        result = result * 10 + (c - '0');
    }
    text = text.slice_from(count);
    return result;
}

static bool take(Str& text, Str prefix) {
    auto rest = text::strip_prefix(text, prefix);
    if (rest)
        text = *rest;
    return bool(rest);
}

static constexpr ParseError invalid{ParseErrorKind::invalid};
static constexpr ParseError out_of_range{ParseErrorKind::out_of_range};

static Result<Date> take_date(Str& text) {
    if (text.is_empty())
        return ParseError{ParseErrorKind::empty};
    i32 year = take_digits(text, 4);
    if (!take(text, "-"))
        return invalid;
    i32 month = take_digits(text, 2);
    if (!take(text, "-"))
        return invalid;
    i32 day = take_digits(text, 2);
    if (year < 0 || month < 0 || day < 0)
        return invalid;
    auto date = Date::make(year, month, day);
    return date ? Result<Date>(*date) : out_of_range;
}

static Result<TimeOfDay> take_time(Str& text) {
    if (text.is_empty())
        return ParseError{ParseErrorKind::empty};
    i32 hour = take_digits(text, 2);
    if (!take(text, ":"))
        return invalid;
    i32 minute = take_digits(text, 2), second = 0, nanosecond = 0;
    if (take(text, ":")) {
        second = take_digits(text, 2);
        if (take(text, ".")) {
            i32 unit = 100'000'000;
            if (text.is_empty() || text[0] < '0' || text[0] > '9')
                return invalid;
            for (; !text.is_empty() && text[0] >= '0' && text[0] <= '9'; unit /= 10) {
                if (unit == 0)
                    return invalid;
                nanosecond += (text[0] - '0') * unit;
                text = text.slice_from(1);
            }
        }
    }
    if (hour < 0 || minute < 0 || second < 0)
        return invalid;
    auto time = TimeOfDay::make(hour, minute, second, nanosecond);
    return time ? Result<TimeOfDay>(*time) : out_of_range;
}

Result<Date> Date::parse(Str text) {
    auto result = take_date(text);
    return result && !text.is_empty() ? invalid : result;
}

Result<TimeOfDay> TimeOfDay::parse(Str text) {
    auto result = take_time(text);
    return result && !text.is_empty() ? invalid : result;
}

Result<DateTime> DateTime::parse(Str text) {
    auto date = take_date(text);
    if (!date)
        return date.error();
    if (!(take(text, "T") || take(text, "t") || take(text, " ")))
        return invalid;
    auto time = take_time(text);
    if (!time)
        return time.error();
    i32 offset = 0;
    if (!take(text, "Z") && !take(text, "z")) {
        bool west = take(text, "-");
        if (!west && !take(text, "+"))
            return invalid;
        auto difference = take_time(text);
        if (!difference)
            return difference.error();
        if (difference->second() != 0 || difference->nanosecond() != 0)
            return invalid;
        offset = difference->hour() * 60 + difference->minute();
        offset = west ? -offset : offset;
    }
    if (!text.is_empty())
        return invalid;
    return DateTime(*date, *time, offset);
}

void format_to(fmt::Formatter& out, const Date& date) {
    out.write(fmt::format("{:04}-{:02}-{:02}", date.year(), date.month(), date.day()));
}

static void append_time(text::String& out, TimeOfDay time) {
    fmt::append(out, "{:02}:{:02}:{:02}", time.hour(), time.minute(), time.second());
    if (i32 rest = time.nanosecond()) {
        fmt::append(out, ".{:09}", rest);
        while (out[out.size() - 1] == '0')
            out.truncate(out.size() - 1);
    }
}

void format_to(fmt::Formatter& out, const TimeOfDay& time) {
    text::String text;
    append_time(text, time);
    out.write(text);
}

void format_to(fmt::Formatter& out, const DateTime& time) {
    text::String text = fmt::format("{}T", time.date());
    append_time(text, time.time());
    i32 offset = time.offset_minutes();
    if (offset == 0) {
        text.append("Z");
    } else {
        text.push(offset < 0 ? '-' : '+');
        offset = offset < 0 ? -offset : offset;
        fmt::append(text, "{:02}:{:02}", offset / 60, offset % 60);
    }
    out.write(text);
}

DateTime Timestamp::to_utc() const {
    return with_offset(0);
}

DateTime Timestamp::with_offset(i32 offset) const {
    constexpr i64 day = 86400;
    // In seconds, since adding the offset to the nanoseconds might leave their range.
    i64 time = to_unix_seconds();
    i64 nanosecond = time_ % 1'000'000'000;  // `time * 1'000'000'000` might leave it too
    if (nanosecond < 0)
        nanosecond += 1'000'000'000;
    time += i64(offset) * 60;
    i64 days = time / day - (time % day < 0);
    return DateTime(*Date::from_unix_days(days),
                    TimeOfDay::from_midnight(seconds(time - days * day) + nanoseconds(nanosecond)),
                    offset);
}

Option<Timestamp> DateTime::to_timestamp() const {
    core::i128 time = core::i128(date_.to_unix_days()) * 86400 - i64(offset_) * 60;
    time = time * 1'000'000'000 + time_.since_midnight().to_nanoseconds();
    if (time < core::min_of<i64> || time > core::max_of<i64>)
        return core::none;
    return Timestamp::from_unix_nanoseconds(static_cast<i64>(time));
}

}  // namespace time
