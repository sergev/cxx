// Package `time`: durations, clocks and dates.
//
//     auto start = time::Instant::now();
//     work();
//     io::println("{} at {}", start.elapsed(), time::Timestamp::now().to_utc());
//     // 1.204ms at 2026-12-31T19:20:04.5Z
//
// There are three kinds of points in time. An `Instant` is good for measuring, a `Timestamp`
// for storing when something happened, and a `DateTime` for people.
//
// Days have 86400 seconds here, as in nearly all computers: leap seconds do not exist. The
// system knows the rules of time zones, and `Zone` reads them:
//
//     auto zone = time::Zone::find("Europe/Berlin");
//     io::println("{}", zone->at(time::Timestamp::now()));
export module time;

export import :duration;
export import :clock;
export import :date;
export import :zone;
