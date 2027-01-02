// Reading clocks, and waiting.
export module time:clock;

import core;
import sys;
import :duration;

export namespace time {

class DateTime;

// A moment while the program runs. Only the time between two of them means something. The clock
// behind it never goes back, so this is the one for measuring.
class Instant {
public:
    static Instant now() { return Instant(sys::steady_clock()); }

    // The time since then.
    Duration elapsed() const { return now() - *this; }

    friend constexpr Duration operator-(Instant a, Instant b) { return nanoseconds(a.time_ - b.time_); }
    friend constexpr Instant operator+(Instant a, Duration b) {
        return Instant((nanoseconds(a.time_) + b).to_nanoseconds());
    }
    friend constexpr Instant operator-(Instant a, Duration b) { return a + -b; }
    friend constexpr bool operator==(Instant, Instant) = default;
    friend constexpr core::Ordering operator<=>(Instant a, Instant b) { return a.time_ <=> b.time_; }

private:
    constexpr explicit Instant(i64 time) : time_(time) {}
    i64 time_;
};

// A moment in history, stored as the nanoseconds since 1970-01-01 in UTC. Covers the years 1678
// to 2261.
class Timestamp {
public:
    // From the clock of the system. It may jump, in both directions, when someone corrects it.
    static Timestamp now() { return from_unix_nanoseconds(sys::wall_clock()); }
    static constexpr Timestamp from_unix_nanoseconds(i64 time) { return Timestamp(time); }
    static constexpr Timestamp from_unix_seconds(i64 time) {
        return Timestamp(seconds(time).to_nanoseconds());
    }

    constexpr i64 to_unix_nanoseconds() const { return time_; }
    // Whole seconds, rounded down, also before 1970.
    constexpr i64 to_unix_seconds() const {
        return time_ / 1'000'000'000 - (time_ % 1'000'000'000 < 0);
    }
    // The date and the time of day, in UTC or with a difference in minutes, which is positive
    // east of Greenwich.
    DateTime to_utc() const;
    DateTime with_offset(core::i32 minutes) const;
    // The same by the clock of the user, or in UTC if nobody knows it. Finds the time zone only
    // once. For more, see `Zone::local`.
    DateTime to_local() const;

    friend constexpr Duration operator-(Timestamp a, Timestamp b) {
        return nanoseconds(a.time_) - nanoseconds(b.time_);
    }
    friend constexpr Timestamp operator+(Timestamp a, Duration b) {
        return Timestamp((nanoseconds(a.time_) + b).to_nanoseconds());
    }
    friend constexpr Timestamp operator-(Timestamp a, Duration b) { return a + -b; }
    friend constexpr bool operator==(Timestamp, Timestamp) = default;
    friend constexpr core::Ordering operator<=>(Timestamp a, Timestamp b) {
        return a.time_ <=> b.time_;
    }

private:
    constexpr explicit Timestamp(i64 time) : time_(time) {}
    i64 time_;
};

// Lets the current thread wait, at least for this time. Returns at once if it is not positive.
inline void sleep(Duration duration) { sys::sleep(duration.to_nanoseconds()); }

}  // namespace time
