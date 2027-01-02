// The local time of a place.
export module time:zone;

import core;
import collections;
import text;
import :clock;
import :date;
import :duration;

namespace time {

// A day of the year and a time, at which a rule like "CET-1CEST,M3.5.0,M10.5.0/3" changes the
// clocks.
struct ChangeRule {
    enum class Form : core::u8 { weekday, without_leap_day, day };
    Form form = Form::weekday;
    i32 month = 0, week = 0;
    i32 day = 0;      // 0 is Sunday, or the first day of the year
    i64 seconds = 0;  // after midnight, by the clocks before the change; may be negative

    i64 in_year(i32 year) const;  // since 1970, in local time
};

struct ZonePeriod {
    i64 seconds;  // east of Greenwich
    i32 minutes;  // the same, rounded
    bool is_summer_time;
    text::String abbreviation;
};

struct ZoneChange {
    i64 time;            // since 1970
    core::usize period;  // what begins
};

}  // namespace time

export namespace time {

enum class ZoneErrorKind : core::u8 {
    not_found,   // there is no such name in the database of the system
    unreadable,  // the system does not allow to read the file
    invalid,     // the file is damaged, or of an unknown kind
};

struct ZoneError {
    ZoneErrorKind kind;
    Str message() const;
};

// What a zone uses at some moment.
struct ZoneOffset {
    i32 minutes;          // the difference from UTC, positive east of Greenwich
    bool is_summer_time;  // as the database says; for Ireland, perhaps in winter
    Str abbreviation;     // such as "CEST", or "+03" if there is none. Belongs to the Zone
};

// When clocks show a date and a time of day.
struct LocalMoments {
    enum class Kind : core::u8 {
        once,     // as usual; both are the same
        twice,    // the clocks were set back, and show it again
        skipped,  // the clocks were set forward, and never show it
    };
    Kind kind;
    // If it is skipped, these are the moments with the differences from UTC after the change and
    // before it. So the clocks show `earlier` too early, and `later` too late, by what was skipped.
    Timestamp earlier, later;
};

// The rules for the clocks of a place, in the past and in the future: a time zone.
//
// They come from the database that the system has in /usr/share/zoneinfo. Its names are such as
// "Europe/Berlin". Long ago, some clocks differed from UTC by a number of seconds that is not a
// whole minute. This is rounded, so then the time of day is wrong by up to half a minute.
class Zone {
public:
    Zone();  // UTC
    // What the user has chosen: the variable TZ with a name or a rule, or otherwise /etc/localtime.
    // UTC if there is neither. Reads the file each time.
    static core::Result<Zone, ZoneError> local();
    // The place with this name. "UTC" always exists.
    static core::Result<Zone, ZoneError> find(Str name);
    // A rule in the form of POSIX, such as "CET-1CEST,M3.5.0,M10.5.0/3". Here the numbers are
    // positive west of Greenwich. Without dates, those of the United States are used.
    static Result<Zone> parse(Str rule);
    // The contents of a file of the database (RFC 9636).
    static core::Result<Zone, ZoneError> from_tzif(core::Span<const core::u8> data);

    // The name or the rule. Can be empty for `local` and `from_tzif`.
    Str name() const { return name_; }

    // What the clocks show at this moment.
    DateTime at(Timestamp moment) const { return moment.with_offset(offset_at(moment).minutes); }
    ZoneOffset offset_at(Timestamp moment) const;
    // When something in `offset_at` changes for the first time after this moment. Nothing if this
    // is not planned.
    Option<Timestamp> next_change(Timestamp moment) const;

    // The moment when the clocks show this. The first one if there are two. If it is skipped, it is
    // as long after the change as it would be without it: 3:30 instead of 2:30. Nothing before 1678
    // and after 2261.
    Option<Timestamp> to_timestamp(Date date, TimeOfDay time) const;
    // The same with all possibilities.
    Option<LocalMoments> moments_of(Date date, TimeOfDay time) const;

    Zone clone() const;

private:
    struct Empty {};
    explicit Zone(Empty) {}
    bool add_rule(Str rule);
    bool add_period(i64 seconds, bool is_summer_time, Str abbreviation);
    core::usize count_changes(i64 time) const;
    const ZonePeriod& period_at(i64 time) const;
    core::usize period_by_rule(i64 time) const;
    Option<i64> change_after(i64 time) const;

    text::String name_;
    collections::Vec<ZonePeriod> periods_;  // the first one is for the time before all changes
    collections::Vec<ZoneChange> changes_;
    // For the time after the last change, if `has_rule_`. Without summer time, both are the same.
    bool has_rule_ = false;
    core::usize standard_ = 0, summer_ = 0;
    ChangeRule start_, end_;
};

}  // namespace time
