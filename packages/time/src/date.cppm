// Dates and times of day.
export module time:date;

import core;
import fmt;
import text;
import :clock;
import :duration;

export namespace time {

using core::i32, core::Option, core::Str, core::u32;

// The result of reading a text. An impossible day, such as February 30, is "out of range".
template <class T> using Result = core::Result<T, text::ParseError>;

enum class Weekday : core::u8 { monday, tuesday, wednesday, thursday, friday, saturday, sunday };
// The English name, such as "Monday".
Str name(Weekday day);
inline void format_to(fmt::Formatter& out, Weekday day) { out.write(name(day)); }

constexpr bool is_leap_year(i32 year) { return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0); }
// 28 to 31. The month is from 1 to 12.
constexpr i32 days_in_month(i32 year, i32 month) {
    core::check(month >= 1 && month <= 12, "the month is not from 1 to 12");
    return month == 2 ? 28 + is_leap_year(year) : 30 + (month + month / 8) % 2;
}

// A day from 0000-01-01 to 9999-12-31, in the calendar that is used today. It is also applied to
// the time before it was introduced.
class Date {
public:
    // Nothing if there is no such day, such as February 30.
    static constexpr Option<Date> make(i32 year, i32 month, i32 day) {
        if (year < 0 || year > 9999 || month < 1 || month > 12 || day < 1 ||
            day > days_in_month(year, month))
            return core::none;
        return Date(year, month, day);
    }
    // Only the form "2026-12-31".
    static Result<Date> parse(Str text);
    // The day so many days after 1970-01-01.
    static constexpr Option<Date> from_unix_days(i64 days);

    constexpr i32 year() const { return year_; }
    constexpr i32 month() const { return month_; }  // from 1
    constexpr i32 day() const { return day_; }      // from 1
    constexpr Weekday weekday() const {
        i64 days = (to_unix_days() + 3) % 7;  // 1970-01-01 was a Thursday
        return static_cast<Weekday>(days < 0 ? days + 7 : days);
    }
    // From 1 to 366.
    constexpr i32 day_of_year() const {
        return static_cast<i32>(to_unix_days() - Date(year_, 1, 1).to_unix_days()) + 1;
    }

    constexpr i64 to_unix_days() const {
        // Count years from March, so that the leap day is the last one. 400 years always have
        // 146097 days; the year 0 gets an offset, so that nothing is negative.
        i64 year = year_ - (month_ <= 2) + 400;
        i64 month = (month_ + 9) % 12;
        return 365 * year + year / 4 - year / 100 + year / 400 + (153 * month + 2) / 5 + day_ - 1 -
               719468 - 146097;
    }
    // Nothing if the result is out of range. The number may be negative.
    constexpr Option<Date> plus_days(i64 days) const;

    friend constexpr bool operator==(Date, Date) = default;
    friend constexpr core::Ordering operator<=>(Date a, Date b) { return a.number() <=> b.number(); }
    template <class H> friend void hash_to(H& hasher, const Date& date) { hasher.add(date.number()); }

private:
    friend class DateTime;
    constexpr Date(i32 year, i32 month, i32 day)
        : year_(static_cast<core::i16>(year)),
          month_(static_cast<core::i8>(month)),
          day_(static_cast<core::i8>(day)) {}
    constexpr i32 number() const { return year_ * 512 + month_ * 32 + day_; }

    core::i16 year_;
    core::i8 month_, day_;
};

constexpr Option<Date> Date::from_unix_days(i64 days) {
    constexpr i64 first = -719528, last = 2932896;  // 0000-01-01 and 9999-12-31
    if (days < first || days > last)
        return core::none;
    days += 719468 + 146097;  // since March 1 of the year -400
    i64 era = days / 146097, rest = days % 146097;
    i64 year = (rest - rest / 1460 + rest / 36524 - rest / 146096) / 365;
    i64 day = rest - (365 * year + year / 4 - year / 100);
    i64 month = (5 * day + 2) / 153;  // from March
    day -= (153 * month + 2) / 5;
    month = month < 10 ? month + 3 : month - 9;
    year += era * 400 - 400 + (month <= 2);
    return Date(static_cast<i32>(year), static_cast<i32>(month), static_cast<i32>(day) + 1);
}

constexpr Option<Date> Date::plus_days(i64 days) const {
    if (days < -4'000'000 || days > 4'000'000)
        return core::none;
    return from_unix_days(to_unix_days() + days);
}

// As "2026-12-31".
void format_to(fmt::Formatter& out, const Date& date);

// A time of day.
class TimeOfDay {
public:
    constexpr TimeOfDay() = default;  // midnight
    // Nothing if a number is too large or negative. There is no second 60.
    static constexpr Option<TimeOfDay> make(i32 hour, i32 minute, i32 second = 0,
                                            i32 nanosecond = 0) {
        if (hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 59 ||
            nanosecond < 0 || nanosecond > 999'999'999)
            return core::none;
        return from_midnight(hours(hour) + minutes(minute) + seconds(second) +
                             nanoseconds(nanosecond));
    }
    // "18:30", "18:30:05" or "18:30:05.25", with at most nine digits after the point.
    static Result<TimeOfDay> parse(Str text);
    // The time so long after midnight. Panics if that is not within one day.
    static constexpr TimeOfDay from_midnight(Duration time) {
        core::check(time >= Duration() && time < days(1), "the time is not within one day");
        TimeOfDay result;
        result.time_ = time;
        return result;
    }

    constexpr i32 hour() const { return static_cast<i32>(time_.to_seconds() / 3600); }
    constexpr i32 minute() const { return static_cast<i32>(time_.to_seconds() / 60 % 60); }
    constexpr i32 second() const { return static_cast<i32>(time_.to_seconds() % 60); }
    constexpr i32 nanosecond() const {
        return static_cast<i32>(time_.to_nanoseconds() % 1'000'000'000);
    }
    constexpr Duration since_midnight() const { return time_; }

    friend constexpr bool operator==(TimeOfDay, TimeOfDay) = default;
    friend constexpr core::Ordering operator<=>(TimeOfDay a, TimeOfDay b) {
        return a.time_ <=> b.time_;
    }

private:
    Duration time_;
};

// As "18:30:05", followed by a fraction if there is one.
void format_to(fmt::Formatter& out, const TimeOfDay& time);

// A date and a time of day, with a fixed difference from UTC.
class DateTime {
public:
    // The offset in minutes is positive east of Greenwich. Panics if it is a day or more.
    constexpr DateTime(Date date, TimeOfDay time, i32 offset_minutes = 0)
        : date_(date), time_(time), offset_(offset_minutes) {
        core::check(offset_ > -1440 && offset_ < 1440, "the offset is a day or more");
    }
    // The form of RFC 3339: "2026-12-31T18:30:05Z" or "2026-12-31 18:30:05.25+02:00". The
    // offset must be there.
    static Result<DateTime> parse(Str text);

    constexpr Date date() const { return date_; }
    constexpr TimeOfDay time() const { return time_; }
    constexpr i32 offset_minutes() const { return offset_; }

    // Nothing if it is before 1678 or after 2261.
    Option<Timestamp> to_timestamp() const;

    // Whether all parts are the same. Compare timestamps to find out what comes first.
    friend constexpr bool operator==(const DateTime&, const DateTime&) = default;

private:
    Date date_;
    TimeOfDay time_;
    i32 offset_;
};

// In the form of RFC 3339, such as "2026-12-31T18:30:05Z".
void format_to(fmt::Formatter& out, const DateTime& time);

// The date and the time of day in UTC, such as "2026-12-31T19:20:04.5Z".
inline void format_to(fmt::Formatter& out, Timestamp time) { format_to(out, time.to_utc()); }

}  // namespace time
