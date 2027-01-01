// Lengths of time.
export module time:duration;

import core;
import fmt;

export namespace time {

using core::f64, core::i64;

// A length of time in nanoseconds, up to 292 years. May be negative. Calculations panic if the
// result is out of range.
class Duration {
public:
    constexpr Duration() = default;  // zero
    static constexpr Duration from_nanoseconds(i64 count) {
        Duration result;
        result.nanoseconds_ = count;
        return result;
    }

    // Whole units. What is left over is dropped.
    constexpr i64 to_nanoseconds() const { return nanoseconds_; }
    constexpr i64 to_microseconds() const { return nanoseconds_ / 1000; }
    constexpr i64 to_milliseconds() const { return nanoseconds_ / 1'000'000; }
    constexpr i64 to_seconds() const { return nanoseconds_ / 1'000'000'000; }
    // With everything after the point.
    constexpr f64 to_seconds_f64() const { return static_cast<f64>(nanoseconds_) / 1e9; }

    friend constexpr bool operator==(Duration, Duration) = default;
    friend constexpr core::Ordering operator<=>(Duration a, Duration b) {
        return a.nanoseconds_ <=> b.nanoseconds_;
    }

    friend constexpr Duration operator+(Duration a, Duration b) {
        i64 result;
        check(!__builtin_add_overflow(a.nanoseconds_, b.nanoseconds_, &result));
        return from_nanoseconds(result);
    }
    friend constexpr Duration operator-(Duration a, Duration b) {
        i64 result;
        check(!__builtin_sub_overflow(a.nanoseconds_, b.nanoseconds_, &result));
        return from_nanoseconds(result);
    }
    friend constexpr Duration operator-(Duration a) { return Duration() - a; }
    friend constexpr Duration operator*(Duration a, i64 factor) {
        i64 result;
        check(!__builtin_mul_overflow(a.nanoseconds_, factor, &result));
        return from_nanoseconds(result);
    }
    friend constexpr Duration operator*(i64 factor, Duration a) { return a * factor; }
    friend constexpr Duration operator/(Duration a, i64 divisor) {
        core::check(divisor != 0, "division by zero");
        check(divisor != -1 || a.nanoseconds_ != core::min_of<i64>);
        return from_nanoseconds(a.nanoseconds_ / divisor);
    }
    constexpr Duration& operator+=(Duration other) { return *this = *this + other; }
    constexpr Duration& operator-=(Duration other) { return *this = *this - other; }

private:
    static constexpr void check(bool in_range) {
        core::check(in_range, "the Duration is out of range");
    }

    i64 nanoseconds_ = 0;
};

constexpr Duration nanoseconds(i64 count) { return Duration::from_nanoseconds(count); }
constexpr Duration microseconds(i64 count) { return nanoseconds(1000) * count; }
constexpr Duration milliseconds(i64 count) { return nanoseconds(1'000'000) * count; }
template <core::Integer T>
constexpr Duration seconds(T count) { return nanoseconds(1'000'000'000) * static_cast<i64>(count); }
template <core::Float T>
constexpr Duration seconds(T count) {
    f64 result = static_cast<f64>(count) * 1e9;
    core::check(result > -0x1p63 && result < 0x1p63, "the Duration is out of range");
    return nanoseconds(static_cast<i64>(result < 0 ? result - 0.5 : result + 0.5));
}
constexpr Duration minutes(i64 count) { return seconds(60) * count; }
constexpr Duration hours(i64 count) { return seconds(3600) * count; }
constexpr Duration days(i64 count) { return seconds(86400) * count; }

// "1.5s", "20ms" or "2h 0m 3.25s". Nothing is rounded.
void format_to(fmt::Formatter& out, Duration duration);

}  // namespace time
