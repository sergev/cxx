module time;

import core;
import collections;
import env;
import sys;
import text;

using collections::Vec;
using core::Span, core::u8, core::u32, core::u64, core::usize;
using text::String;

namespace time {

static constexpr i64 day = 86400;
static constexpr i64 last_timestamp = 9'223'372'035;  // in seconds

static i64 round_down(i64 value, i64 unit) {
    return value / unit - (value % unit < 0);
}

static Option<Timestamp> timestamp_of(i64 seconds, i32 nanosecond = 0) {
    if (seconds < -last_timestamp || seconds > last_timestamp)
        return core::none;
    return Timestamp::from_unix_seconds(seconds) + nanoseconds(nanosecond);
}

Str ZoneError::message() const {
    switch (kind) {
    case ZoneErrorKind::not_found: return "there is no such time zone";
    case ZoneErrorKind::unreadable: return "the file of the time zone cannot be read";
    case ZoneErrorKind::invalid: return "the file of the time zone is not valid";
    }
    return "?";
}

// Rules

i64 ChangeRule::in_year(i32 year) const {
    // Not with `Date`, because the year can be one before or after its range.
    const i64 before = i64(year) + 399;  // full years since the year -399, where a cycle begins
    i64 days = before * 365 + before / 4 - before / 100 + before / 400 - 719162 - 146097;
    if (form != Form::weekday) {
        const bool has_passed = form == Form::without_leap_day && is_leap_year(year) && day >= 59;
        return (days + day + has_passed) * time::day + seconds;
    }
    for (i32 i = 1; i < month; i++)
        days += days_in_month(year, i);
    const i64 weekday = ((days + 4) % 7 + 7) % 7;  // 1970-01-01 was a Thursday
    i64 in_month = (day - weekday + 7) % 7 + (week - 1) * 7;
    if (in_month >= days_in_month(year, month))
        in_month -= 7;
    return (days + in_month) * time::day + seconds;
}

static bool is_letter(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}
static bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

static bool take(Str& text, char c) {
    if (text.is_empty() || text[0] != c)
        return false;
    text = text.slice_from(1);
    return true;
}

static bool take_number(Str& text, i32& number, i32 least, i32 most) {
    usize size = 0;
    number = 0;
    for (; size < text.size() && size < 4 && is_digit(text[size]); size++)
        number = number * 10 + (text[size] - '0');
    text = text.slice_from(size);
    return size > 0 && size < 4 && number >= least && number <= most;
}

// "CET" or "<+03>".
static bool take_abbreviation(Str& text, Str& name) {
    const bool is_quoted = take(text, '<');
    usize size = 0;
    while (size < text.size() &&
           (is_letter(text[size]) ||
            (is_quoted && (is_digit(text[size]) || text[size] == '+' || text[size] == '-'))))
        size++;
    name = text.slice(0, size);
    text = text.slice_from(size);
    return size >= 3 && (!is_quoted || take(text, '>'));
}

// "2", "-3:30" or "+1:02:03", in seconds.
static bool take_seconds(Str& text, i64& seconds, i32 most_hours) {
    const bool is_negative = take(text, '-');
    if (!is_negative)
        (void)take(text, '+');
    i32 hour = 0, minute = 0, second = 0;
    if (!take_number(text, hour, 0, most_hours))
        return false;
    if (take(text, ':')) {
        if (!take_number(text, minute, 0, 59))
            return false;
        if (take(text, ':') && !take_number(text, second, 0, 59))
            return false;
    }
    seconds = hour * 3600 + minute * 60 + second;
    if (is_negative)
        seconds = -seconds;
    return true;
}

// ",M3.5.0/3", ",J60" or ",59".
static bool take_change(Str& text, ChangeRule& rule) {
    if (!take(text, ','))
        return false;
    if (take(text, 'M')) {
        rule.form = ChangeRule::Form::weekday;
        if (!take_number(text, rule.month, 1, 12) || !take(text, '.') ||
            !take_number(text, rule.week, 1, 5) || !take(text, '.') ||
            !take_number(text, rule.day, 0, 6))
            return false;
    } else if (take(text, 'J')) {
        rule.form = ChangeRule::Form::without_leap_day;
        if (!take_number(text, rule.day, 1, 365))
            return false;
        rule.day--;
    } else {
        rule.form = ChangeRule::Form::day;
        if (!take_number(text, rule.day, 0, 365))
            return false;
    }
    rule.seconds = 2 * 3600;
    return !take(text, '/') || take_seconds(text, rule.seconds, 167);
}

bool Zone::add_period(i64 seconds, bool is_summer_time, Str abbreviation) {
    if (seconds <= -day || seconds >= day)
        return false;
    const i32 minutes = static_cast<i32>(round_down(seconds + 30, 60));
    if (minutes <= -1440 || minutes >= 1440)
        return false;
    periods_.push({seconds, minutes, is_summer_time, String(abbreviation)});
    return true;
}

bool Zone::add_rule(Str rule) {
    Str name;
    i64 seconds = 0;
    if (!take_abbreviation(rule, name) || !take_seconds(rule, seconds, 24) ||
        !add_period(-seconds, false, name))
        return false;
    has_rule_ = true;
    standard_ = summer_ = periods_.size() - 1;
    if (rule.is_empty())
        return true;
    if (!take_abbreviation(rule, name))
        return false;
    seconds -= 3600;
    if (!rule.is_empty() && rule[0] != ',' && !take_seconds(rule, seconds, 24))
        return false;
    if (!add_period(-seconds, true, name))
        return false;
    summer_ = periods_.size() - 1;
    if (rule.is_empty())
        rule = ",M3.2.0,M11.1.0";
    return take_change(rule, start_) && take_change(rule, end_) && rule.is_empty();
}

// Files

namespace {

// Takes big-endian numbers from data whose size was checked before.
struct Numbers {
    Span<const u8> rest;

    u8 byte() {
        const u8 result = rest[0];
        rest = rest.slice_from(1);
        return result;
    }
    u32 four() {
        u32 result = 0;
        for (int i = 0; i < 4; i++)
            result = result << 8 | byte();
        return result;
    }
    i64 signed_four() { return static_cast<i32>(four()); }
    i64 signed_eight() {
        const u64 high = four();
        return static_cast<i64>(high << 32 | four());
    }
};

struct Header {
    u8 version;
    u64 is_ut_count, is_standard_count, leap_count, time_count, type_count, text_size;

    // Of what follows, if each time has so many bytes.
    u64 size(u64 time_size) const {
        return time_count * (time_size + 1) + type_count * 6 + text_size +
               leap_count * (time_size + 4) + is_standard_count + is_ut_count;
    }
};

}  // namespace

static Option<Header> take_header(Span<const u8>& data) {
    if (data.size() < 44 || data[0] != 'T' || data[1] != 'Z' || data[2] != 'i' || data[3] != 'f')
        return core::none;
    Header header{};
    header.version = data[4];
    Numbers numbers{data.slice(20, 44)};
    header.is_ut_count = numbers.four();
    header.is_standard_count = numbers.four();
    header.leap_count = numbers.four();
    header.time_count = numbers.four();
    header.type_count = numbers.four();
    header.text_size = numbers.four();
    data = data.slice_from(44);
    return header;
}

core::Result<Zone, ZoneError> Zone::from_tzif(Span<const u8> data) {
    constexpr ZoneError invalid{ZoneErrorKind::invalid};
    auto header = take_header(data);
    u64 time_size = 4;
    if (header && header->version >= '2') {  // the same follows again with larger numbers
        if (header->size(4) > data.size())
            return invalid;
        data = data.slice_from(header->size(4));
        header = take_header(data);
        time_size = 8;
    }
    // With leap seconds, all moments would mean something else.
    if (!header || header->size(time_size) > data.size() || header->leap_count != 0 ||
        header->type_count == 0 || header->type_count > 256)
        return invalid;

    Numbers times{data}, indices{data.slice_from(header->time_count * time_size)};
    Numbers types{indices.rest.slice_from(header->time_count)};
    const Span<const u8> texts = types.rest.slice_from(header->type_count * 6)
                                     .slice(0, header->text_size);
    Zone zone{Empty()};
    for (u64 i = 0; i < header->type_count; i++) {
        const i64 seconds = types.signed_four();
        const u8 is_summer_time = types.byte();
        const usize start = types.byte();
        usize end = start;
        while (end < texts.size() && texts[end] != 0)
            end++;
        if (is_summer_time > 1 || end >= texts.size())
            return invalid;
        auto abbreviation = text::as_utf8(texts.slice(start, end));
        if (!abbreviation || !zone.add_period(seconds, is_summer_time, *abbreviation))
            return invalid;
    }
    for (u64 i = 0; i < header->time_count; i++) {
        const i64 time = time_size == 8 ? times.signed_eight() : times.signed_four();
        const usize period = indices.byte();
        if (period >= header->type_count || (i > 0 && time <= zone.changes_.last()->time))
            return invalid;
        zone.changes_.push({time, period});
    }
    if (time_size == 8) {  // a rule between two ends of lines
        auto rule = text::as_utf8(data.slice_from(header->size(8)));
        if (!rule || !take(*rule, '\n'))
            return invalid;
        auto end = text::position_of(*rule, "\n");
        if (!end || (*end > 0 && !zone.add_rule(rule->slice(0, *end))))
            return invalid;
    }
    return zone;
}

static core::Result<Zone, ZoneError> read_zone(Str path) {
    constexpr usize largest = 1 << 20;  // usually 1 to 4 KiB
    auto file = sys::open(path, sys::OpenMode::read);
    if (!file) {
        const sys::ErrorKind kind = file.error().kind;
        return ZoneError{kind == sys::ErrorKind::not_found || kind == sys::ErrorKind::not_directory
                             ? ZoneErrorKind::not_found : ZoneErrorKind::unreadable};
    }
    Vec<u8> data;
    for (usize size = 0;;) {
        data.resize(size + 8192, u8(0));
        auto count = sys::read(*file, data.slice(size, data.size()));
        size += count ? *count : 0;
        if (count && *count > 0 && size <= largest)
            continue;
        (void)sys::close(*file);
        if (!count)
            return ZoneError{count.error().kind == sys::ErrorKind::is_directory
                                 ? ZoneErrorKind::not_found : ZoneErrorKind::unreadable};
        if (size > largest)
            return ZoneError{ZoneErrorKind::invalid};
        return Zone::from_tzif(data.slice(0, size));
    }
}

// Names cannot lead to other directories.
static bool is_zone_name(Str name) {
    for (char c : name)
        if (!is_letter(c) && !is_digit(c) && !text::contains("+-_/", Str(&c, 1)))
            return false;
    return !name.is_empty() && name[0] != '/' && name.size() <= 255;
}

core::Result<Zone, ZoneError> Zone::find(Str name) {
    if (!is_zone_name(name))
        return ZoneError{ZoneErrorKind::not_found};
    if (name == "UTC")
        return Zone();
    auto zone = read_zone(text::concat("/usr/share/zoneinfo/", name));
    if (zone)
        zone->name_ = String(name);
    return zone;
}

core::Result<Zone, ZoneError> Zone::local() {
    if (auto variable = env::variable("TZ")) {
        Str value = *variable;
        (void)take(value, ':');
        if (value.is_empty())
            return Zone();
        if (value[0] == '/')
            return read_zone(value);
        auto zone = find(value);
        if (!zone)
            if (auto rule = parse(value))
                return *core::move(rule);
        return zone;
    }
    constexpr Str path = "/etc/localtime";
    auto zone = read_zone(path);
    if (!zone)
        return zone.error().kind == ZoneErrorKind::not_found ? core::Result<Zone, ZoneError>(Zone())
                                                             : core::move(zone);
    char buffer[4096];
    if (auto target = sys::read_link(path, buffer))
        if (auto parts = text::split_once(*target, "zoneinfo/"); parts && is_zone_name(parts->after))
            zone->name_ = String(parts->after);
    return zone;
}

Result<Zone> Zone::parse(Str rule) {
    if (rule.is_empty())
        return text::ParseError{text::ParseErrorKind::empty};
    Zone zone{Empty()};
    if (!zone.add_rule(rule))
        return text::ParseError{text::ParseErrorKind::invalid};
    zone.name_ = String(rule);
    return zone;
}

Zone::Zone() : name_("UTC") {
    (void)add_period(0, false, "UTC");
}

Zone Zone::clone() const {
    Zone result{Empty()};
    result.name_ = name_.clone();
    for (const ZonePeriod& period : periods_)
        result.periods_.push({period.seconds, period.minutes, period.is_summer_time,
                              period.abbreviation.clone()});
    result.changes_ = changes_.clone();
    result.has_rule_ = has_rule_;
    result.standard_ = standard_;
    result.summer_ = summer_;
    result.start_ = start_;
    result.end_ = end_;
    return result;
}

// Looking up

static i32 year_of(i64 time) {
    return Date::from_unix_days(round_down(time, day))->year();
}

// The times passed to the following functions are at most some days outside of those of a
// Timestamp.

usize Zone::period_by_rule(i64 time) const {
    if (standard_ == summer_)
        return standard_;
    usize result = standard_;
    i64 latest = core::min_of<i64>;
    const i32 year = year_of(time);
    for (i32 y = year - 1; y <= year + 1; y++) {
        const i64 start = start_.in_year(y) - periods_[standard_].seconds;
        const i64 end = end_.in_year(y) - periods_[summer_].seconds;
        if (end <= time && end > latest) {
            latest = end;
            result = standard_;
        }
        // If one summer begins when the last one ends, it never ends.
        if (start <= time && start >= latest) {
            latest = start;
            result = summer_;
        }
    }
    return result;
}

// The number of changes up to this time, without those by the rule.
usize Zone::count_changes(i64 time) const {
    usize low = 0, high = changes_.size();
    while (low < high) {
        const usize middle = low + (high - low) / 2;
        if (changes_[middle].time <= time)
            low = middle + 1;
        else
            high = middle;
    }
    return low;
}

const ZonePeriod& Zone::period_at(i64 time) const {
    const usize count = count_changes(time);
    if (has_rule_ && count == changes_.size())
        return periods_[period_by_rule(time)];
    return periods_[count == 0 ? 0 : changes_[count - 1].period];
}

// The next time when something may change.
Option<i64> Zone::change_after(i64 time) const {
    if (const usize count = count_changes(time); count < changes_.size())
        return changes_[count].time;
    if (!has_rule_ || standard_ == summer_)
        return core::none;
    Option<i64> result;
    const i32 year = year_of(time);
    for (i32 y = year - 1; y <= year + 2; y++)
        for (i64 next : {start_.in_year(y) - periods_[standard_].seconds,
                         end_.in_year(y) - periods_[summer_].seconds})
            if (next > time && (!result || next < *result))
                result = next;
    return result;
}

ZoneOffset Zone::offset_at(Timestamp moment) const {
    const ZonePeriod& period = period_at(moment.to_unix_seconds());
    return {period.minutes, period.is_summer_time, period.abbreviation};
}

Option<Timestamp> Zone::next_change(Timestamp moment) const {
    i64 time = moment.to_unix_seconds();
    // The rule repeats itself, so if nothing has changed in some years, nothing will.
    const i64 end = core::min(
        core::max(time, changes_.is_empty() ? time : core::min(changes_.last()->time, last_timestamp)) +
            10 * 366 * day, last_timestamp);
    while (auto next = change_after(time)) {
        time = *next;
        if (time > end)
            break;
        const ZonePeriod& before = period_at(time - 1);
        const ZonePeriod& after = period_at(time);
        if (before.minutes != after.minutes || before.is_summer_time != after.is_summer_time ||
            before.abbreviation != after.abbreviation)
            return timestamp_of(time);
    }
    return core::none;
}

Option<LocalMoments> Zone::moments_of(Date date, TimeOfDay time_of_day) const {
    const i64 local = date.to_unix_days() * day + time_of_day.since_midnight().to_seconds();
    const i32 nanosecond = time_of_day.nanosecond();
    if (local < -last_timestamp - day || local > last_timestamp + day)
        return core::none;
    Option<i64> first, last, skipped_first, skipped_last;
    // All periods that are possible, because no offset has a whole day.
    i64 change = local - day;
    i64 before = period_at(change).minutes * 60;
    for (bool is_start = true;; is_start = false) {
        const i64 after = is_start ? before : period_at(change).minutes * 60;
        const i64 moment = local - after;
        if (period_at(moment).minutes * 60 == after) {
            first = first ? core::min(*first, moment) : moment;
            last = last ? core::max(*last, moment) : moment;
        }
        if (change + before <= local && local < change + after) {
            skipped_first = moment;
            skipped_last = local - before;
        }
        before = after;
        auto next = change_after(change);
        if (!next || *next > local + day)
            break;
        change = *next;
    }
    using Kind = LocalMoments::Kind;
    Kind kind = Kind::skipped;
    if (first) {
        kind = *first == *last ? Kind::once : Kind::twice;
    } else {
        first = skipped_first;
        last = skipped_last;
    }
    if (!first)
        return core::none;
    auto earlier = timestamp_of(*first, nanosecond), later = timestamp_of(*last, nanosecond);
    if (!earlier || !later)
        return core::none;
    return LocalMoments{kind, *earlier, *later};
}

Option<Timestamp> Zone::to_timestamp(Date date, TimeOfDay time) const {
    auto moments = moments_of(date, time);
    if (!moments)
        return core::none;
    return moments->kind == LocalMoments::Kind::skipped ? moments->later : moments->earlier;
}

DateTime Timestamp::to_local() const {
    static const Zone zone = [] {
        auto local = Zone::local();
        return local ? *core::move(local) : Zone();
    }();
    return zone.at(*this);
}

}  // namespace time
