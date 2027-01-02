# time

Durations, clocks, dates and time zones.

```toml
[dependencies]
time = "0.1"
```

```cpp
import io;
import time;

int main() {
    auto start = time::Instant::now();
    time::sleep(time::milliseconds(2));
    if (start.elapsed() >= time::milliseconds(2))
        io::println("it took at least {}", time::milliseconds(2));
    auto moment = time::Timestamp::from_unix_seconds(1'767'225'600);
    io::println("{} is a {}", moment, moment.to_utc().date().weekday());
}
```

```text
it took at least 2ms
2026-01-01T00:00:00Z is a Thursday
```

## Overview

| Type | Use it for |
|---|---|
| [`Duration`](#duration) | A length of time |
| [`Instant`](#instant) | Measuring how long something takes |
| [`Timestamp`](#timestamp) | Storing when something happened |
| [`DateTime`](#datetime) | Showing it to people |
| [`Date`](#date), [`TimeOfDay`](#timeofday), [`Weekday`](#weekday) | Its parts |
| [`Zone`](#zone) | The local time of a place, with summer time |

- A day has 86400 seconds: leap seconds do not exist here.
- `Timestamp::now().to_local()` is the date and the time by the clock of the user.
- All these types except `Zone` can be printed with `{}`.

## `Duration`

Nanoseconds, up to 292 years. It may be negative. Calculations panic if the result is out of range.

| Call | Result |
|---|---|
| `nanoseconds(n)`, `microseconds(n)`, `milliseconds(n)` | |
| `seconds(n)`, `seconds(1.5)` | Also for floating-point numbers |
| `minutes(n)`, `hours(n)`, `days(n)` | |
| `d.to_nanoseconds()`, `d.to_microseconds()`, `d.to_milliseconds()`, `d.to_seconds()` | Whole units. The rest is dropped |
| `d.to_seconds_f64()` | With everything after the point |
| `a + b`, `a - b`, `a * n`, `a / n`, `a < b` | |
| `Duration::from_nanoseconds(n)` | The same as `nanoseconds(n)` |

```cpp
auto d = time::hours(2) + time::seconds(3.25);
io::println("{}, or {} ms", d, d.to_milliseconds());
```

```text
2h 0m 3.25s, or 7203250 ms
```

## `Instant`

A moment while the program runs. Its clock never goes back.

| Call | Result |
|---|---|
| `Instant::now()` | |
| `i.elapsed()` | The `Duration` since then |
| `a - b`, `a + duration`, `a < b` | |

`sleep(duration)` lets the current thread wait.

## `Timestamp`

A moment in history, from the year 1678 to 2261.

| Call | Result |
|---|---|
| `Timestamp::now()` | From the clock of the system, which jumps when somebody corrects it |
| `Timestamp::from_unix_seconds(n)`, `Timestamp::from_unix_nanoseconds(n)` | Since 1970-01-01 in UTC |
| `t.to_unix_seconds()`, `t.to_unix_nanoseconds()` | |
| `t.to_utc()` | The `DateTime` in UTC |
| `t.to_local()` | The `DateTime` by the clock of the user, or in UTC if nobody knows it. Finds the zone only once |
| `t.with_offset(minutes)` | The `DateTime` with a difference from UTC, positive in the east |
| `a - b`, `a + duration`, `a < b` | |

## `DateTime`

A `Date` and a `TimeOfDay`, with a fixed difference from UTC.

| Call | Result |
|---|---|
| `DateTime(date, time, offset_minutes)` | In UTC without the last argument |
| `DateTime::parse(text)` | From the form of RFC 3339: `2026-12-31 18:30:05.25+02:00` |
| `t.date()`, `t.time()`, `t.offset_minutes()` | Its parts |
| `t.to_timestamp()` | An `Option`; nothing before 1678 and after 2261 |

To find out which one is earlier, compare their timestamps.

```cpp
auto t = time::DateTime::parse("2026-12-31T23:30:00-05:00");
io::println("{}", t->to_timestamp()->to_utc());
```

```text
2027-01-01T04:30:00Z
```

## `Date`

A day from 0000-01-01 to 9999-12-31, in the calendar of today.

| Call | Result |
|---|---|
| `Date::make(year, month, day)` | An `Option`; nothing if there is no such day |
| `Date::parse("2026-12-31")` | A `Result`. Only this form |
| `d.year()`, `d.month()`, `d.day()` | Months and days start at 1 |
| `d.weekday()`, `d.day_of_year()` | |
| `d.plus_days(n)` | An `Option` with the day `n` days later; `n` may be negative |
| `d.to_unix_days()`, `Date::from_unix_days(n)` | Days since 1970-01-01 |
| `is_leap_year(year)`, `days_in_month(year, month)` | |

```cpp
auto date = *time::Date::make(2028, 2, 28);
io::println("{} {} {}", *date.plus_days(1), *date.plus_days(2), date < *time::Date::parse("2028-03-01"));
```

```text
2028-02-29 2028-03-01 true
```

A `Date` can be a key in a `Map`.

## `TimeOfDay`

| Call | Result |
|---|---|
| `TimeOfDay()` | Midnight |
| `TimeOfDay::make(hour, minute, second, nanosecond)` | An `Option`. The last two may be left out |
| `TimeOfDay::parse("18:30:05.25")` | A `Result`. Seconds and fraction may be left out |
| `TimeOfDay::from_midnight(duration)`, `t.since_midnight()` | Panics if it is not within one day |
| `t.hour()`, `t.minute()`, `t.second()`, `t.nanosecond()` | |

## `Weekday`

`monday`, `tuesday`, `wednesday`, `thursday`, `friday`, `saturday` and `sunday`. `name(day)` is the
English name, such as "Monday".

## `Zone`

The rules for the clocks of a place, in the past and in the future. They come from the database of
the system in `/usr/share/zoneinfo`. Small Linux systems do not have it; its package is usually
called `tzdata`.

| Call | Result |
|---|---|
| `Zone()` | UTC |
| `Zone::find("Europe/Berlin")` | A `Result` with the place of this name |
| `Zone::local()` | A `Result` with what the user has chosen, by the variable `TZ` or for the system. UTC if there is nothing |
| `Zone::parse("CET-1CEST,M3.5.0,M10.5.0/3")` | A `Result` with a rule in the form of POSIX, where the numbers are positive in the west |
| `Zone::from_tzif(bytes)` | A `Result` from the contents of a file of the database |
| `z.name()` | The name or the rule, or an empty text if nobody knows it |
| `z.at(timestamp)` | The `DateTime` that the clocks show |
| `z.offset_at(timestamp)` | A `ZoneOffset` with `minutes`, `is_summer_time`, and an `abbreviation` such as "CEST" |
| `z.next_change(timestamp)` | An `Option` with the next moment when the offset changes |
| `z.to_timestamp(date, time)` | An `Option` with the moment when the clocks show this |
| `z.moments_of(date, time)` | An `Option` with `LocalMoments`, which tell more |
| `z.clone()` | A copy |

```cpp
auto zone = time::Zone::parse("CET-1CEST,M3.5.0,M10.5.0/3");
auto moment = *time::DateTime::parse("2026-07-01T12:00:00Z")->to_timestamp();
io::println("{} {}", zone->at(moment), zone->offset_at(moment).abbreviation);
io::println("{}", zone->at(*zone->next_change(moment)));
```

```text
2026-07-01T14:00:00+02:00 CEST
2026-10-25T02:00:00+01:00
```

**Clocks that are changed show some times twice, and never show others.** `to_timestamp` takes the
first moment if there are two. A time that is skipped becomes a later one: 3:30 instead of 2:30.
`LocalMoments` has the `kind`, which is `once`, `twice` or `skipped`, and two moments, `earlier` and
`later`:

```cpp
auto zone = time::Zone::parse("CET-1CEST,M3.5.0,M10.5.0/3");
auto moments = *zone->moments_of(*time::Date::make(2026, 10, 25), *time::TimeOfDay::make(2, 30));
if (moments.kind == time::LocalMoments::Kind::twice)
    io::println("{} and {}", zone->at(moments.earlier), zone->at(moments.later));
```

```text
2026-10-25T02:30:00+02:00 and 2026-10-25T02:30:00+01:00
```

- For an appointment in the future, store the date, the time of day and the name of the zone. A
  country can change its rules, and then a stored `Timestamp` is wrong.
- `to_local` and a `Zone` do not notice if the user or the system changes something later.
- Before about 1970, some clocks differed from UTC by a number of seconds. This is rounded to
  minutes.
- For Ireland, `is_summer_time` can be true in winter and not in summer, because its law says so.
  This depends on the version of the database.

## Errors

The functions `parse` return a `Result<T>`, whose error is a
[`text::ParseError`](../text/README.md#numbers). A day that does not exist, such as February 30, is
"out of range".

The other functions of `Zone` fail with a `ZoneError`, which has a `kind` and a `message()`:

| `ZoneErrorKind` | |
|---|---|
| `not_found` | There is no such name, or no database |
| `unreadable` | The system does not allow to read the file |
| `invalid` | The file is damaged, or counts leap seconds |

## See also

- [`fs`](../fs/README.md): when a file was modified
- [`fmt`](../fmt/README.md): printing
