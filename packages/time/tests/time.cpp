import core;
import fmt;
import test;
import text;
import time;

using namespace core;
using time::Date, time::DateTime, time::Duration, time::Instant, time::TimeOfDay, time::Timestamp;

namespace {

struct Named {
    Duration duration;
    Str text;
};

}  // namespace

static_assert(time::minutes(2) == time::seconds(120) && time::days(1) > time::hours(23));
static_assert(Date::make(2000, 3, 1)->to_unix_days() == 11017);

static test::Case durations{"Duration", [] {
    test::equal(time::milliseconds(1500).to_seconds(), 1);
    test::equal(time::milliseconds(1500).to_seconds_f64(), 1.5);
    test::equal(time::seconds(0.25).to_milliseconds(), 250);
    test::equal(time::seconds(-1e-9).to_nanoseconds(), -1);
    test::equal(time::seconds(7) / 2 - time::seconds(3), time::milliseconds(500));
    Duration d = time::seconds(1);
    d += 2 * d;
    test::equal(-d, time::seconds(-3));
    test::panics([] { (void)time::days(200000); }, "out of range");
    test::panics([] { (void)time::seconds(1e10); }, "out of range");
    test::panics([] { (void)(time::seconds(1) / 0); }, "division by zero");
    for (auto& [duration, text] : std::initializer_list<Named>{
             {time::seconds(0), "0s"}, {time::milliseconds(1500), "1.5s"},
             {time::nanoseconds(1'204'050), "1.20405ms"}, {time::microseconds(-20), "-20us"},
             {time::nanoseconds(999), "999ns"}, {time::seconds(61.25), "1m 1.25s"},
             {time::hours(26) + time::seconds(3), "26h 0m 3s"},
             {time::nanoseconds(min_of<i64>), "-2562047h 47m 16.854775808s"}})
        test::equal(fmt::format("{}", duration), text);
    test::equal(fmt::format("{:>6}|", time::seconds(5)), "    5s|");
}};

static test::Case clocks{"Instant, Timestamp and sleep", [] {
    Instant start = Instant::now();
    time::sleep(time::milliseconds(20));
    test::check(start.elapsed() >= time::milliseconds(20) && start.elapsed() < time::seconds(10));
    time::sleep(time::seconds(-1));
    test::check(start + time::seconds(1) > start && start - time::seconds(1) < start);
    test::check(Timestamp::now() > Timestamp::from_unix_seconds(1'700'000'000));
    test::equal(Timestamp::from_unix_nanoseconds(-1).to_unix_seconds(), -1);
    test::equal(Timestamp::from_unix_seconds(5) - Timestamp::from_unix_seconds(3), time::seconds(2));
}};

static test::Case dates{"Date", [] {
    test::check(!Date::make(2023, 2, 29) && !Date::make(1900, 2, 29) && bool(Date::make(2000, 2, 29)));
    test::check(!Date::make(2023, 13, 1) && !Date::make(2023, 4, 31) && !Date::make(10000, 1, 1));
    test::equal(Date::from_unix_days(0), *Date::make(1970, 1, 1));
    test::equal(fmt::format("{} {}", *Date::make(2026, 12, 31), Date::make(2026, 12, 31)->weekday()),
                "2026-12-31 Thursday");
    test::equal(Date::make(2024, 12, 31)->day_of_year(), 366);
    test::equal(Date::make(2024, 2, 28)->plus_days(2), *Date::make(2024, 3, 1));
    test::check(!Date::make(9999, 12, 31)->plus_days(1) && !Date::make(0, 1, 1)->plus_days(-1));
    test::equal(*Date::parse("0031-01-02"), *Date::make(31, 1, 2));
    using enum text::ParseErrorKind;
    test::check(Date::parse("").error().kind == empty && Date::parse("2026").error().kind == invalid &&
                Date::parse("2026-02-30").error().kind == out_of_range);
    for (Str wrong : std::initializer_list<Str>{"", "2026-1-2", "2026-01-32", "2026-01-02x", "20260102",
                                                "-026-01-02"})
        test::check(!Date::parse(wrong));
    // every day, compared to counting
    i32 year = 0, month = 1, day = 1, weekday = 5;  // 0000-01-01 was a Saturday
    bool ok = true;
    for (i64 days = -719528; days <= 2932896; days++) {
        auto date = *Date::from_unix_days(days);
        ok = ok && date == *Date::make(year, month, day) && date.to_unix_days() == days &&
             i32(date.weekday()) == weekday;
        weekday = (weekday + 1) % 7;
        if (++day > time::days_in_month(year, month)) {
            day = 1;
            if (++month > 12)
                month = 1, year++;
        }
    }
    test::check(ok);
    test::equal(year, 10000);
}};

static test::Case date_times{"DateTime", [] {
    auto moment = Timestamp::from_unix_seconds(1'000'000'000) + time::milliseconds(250);
    test::equal(fmt::format("{}", moment.to_utc()), "2001-09-09T01:46:40.25Z");
    test::equal(fmt::format("{}", moment.with_offset(-210)), "2001-09-08T22:16:40.25-03:30");
    test::equal(moment.with_offset(330).to_timestamp(), moment);
    for (i64 extreme : {min_of<i64>, i64(-1), max_of<i64>}) {
        auto t = Timestamp::from_unix_nanoseconds(extreme);
        test::equal(t.with_offset(-1439).to_timestamp(), t);
        test::equal(DateTime::parse(fmt::format("{}", t.with_offset(840)))->to_timestamp(), t);
    }
    test::equal(DateTime::parse("2001-09-09 03:46:40.250+02:00")->to_timestamp(), moment);
    test::check(!DateTime::parse("3000-01-01T00:00:00Z")->to_timestamp());
    for (Str wrong : std::initializer_list<Str>{
             "2001-09-09", "2001-09-09T01:46:40", "2001-09-09T24:00:00Z", "2001-09-09T01:46:60Z",
             "2001-09-09T01:46:40.Z", "2001-09-09T01:46:40.1234567891Z", "2001-09-09T01:46:40Z ",
             "2001-09-09T01:46:40+2:00", "2001-09-09T01:46:40+02:00:30", "2001-09-09T1:46:40Z"})
        test::check(!DateTime::parse(wrong));
    test::equal(TimeOfDay::parse("18:30")->since_midnight(), time::minutes(1110));
    test::equal(fmt::format("{}", *TimeOfDay::make(7, 5, 9, 1000)), "07:05:09.000001");
    test::panics([] { DateTime(*Date::make(2000, 1, 1), TimeOfDay(), 1440); });
}};

static test::Case timestamp_text{"a Timestamp as text", [] {
    test::equal(fmt::format("{}", time::Timestamp::from_unix_seconds(0)), "1970-01-01T00:00:00Z");
}};
