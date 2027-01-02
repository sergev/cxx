import core;
import collections;
import fmt;
import test;
import text;
import time;

using namespace core;
using text::String;
using collections::Vec;
using time::Date, time::TimeOfDay, time::Timestamp, time::Zone, time::ZoneErrorKind;
using Kind = time::LocalMoments::Kind;

static Timestamp moment(Str text) {
    return *time::DateTime::parse(text)->to_timestamp();
}

static String shown(const Zone& zone, Str text) {
    const Timestamp t = moment(text);
    const auto offset = zone.offset_at(t);
    return fmt::format("{} {}{}", zone.at(t), offset.abbreviation,
                       offset.is_summer_time ? Str("*") : Str());
}

static test::Case rules{"Zone by a rule", [] {
    const Zone berlin = *Zone::parse("CET-1CEST,M3.5.0,M10.5.0/3");
    test::equal(berlin.name(), "CET-1CEST,M3.5.0,M10.5.0/3");
    test::equal(shown(berlin, "2026-03-29T00:59:59Z"), "2026-03-29T01:59:59+01:00 CET");
    test::equal(shown(berlin, "2026-03-29T01:00:00Z"), "2026-03-29T03:00:00+02:00 CEST*");
    test::equal(shown(berlin, "2026-10-25T00:59:59.5Z"), "2026-10-25T02:59:59.5+02:00 CEST*");
    test::equal(shown(berlin, "2026-10-25T01:00:00Z"), "2026-10-25T02:00:00+01:00 CET");
    test::equal(*berlin.next_change(moment("2026-01-01T00:00:00Z")), moment("2026-03-29T01:00:00Z"));
    test::equal(*berlin.next_change(moment("2026-03-29T01:00:00Z")), moment("2026-10-25T01:00:00Z"));

    // South of the equator, without dates, and with all other forms.
    test::equal(shown(*Zone::parse("AEST-10AEDT,M10.1.0,M4.1.0/3"), "2026-01-01T00:00:00Z"),
                "2026-01-01T11:00:00+11:00 AEDT*");
    test::equal(shown(*Zone::parse("EST5EDT"), "2026-03-08T07:00:00Z"), "2026-03-08T03:00:00-04:00 EDT*");
    test::equal(shown(*Zone::parse("<+0330>-3:30"), "2026-01-01T00:00:00Z"), "2026-01-01T03:30:00+03:30 +0330");
    // Only one of them counts February 29.
    for (auto [rule, year, change] : std::initializer_list<Str[3]>{
             {"AAA0BBB,J60/0,J300/0", "2028", "2028-03-01"}, {"AAA0BBB,J60/0,J300/0", "2027", "2027-03-01"},
             {"AAA0BBB,59/0,300/0", "2028", "2028-02-29"}, {"AAA0BBB,59/0,300/0", "2027", "2027-03-01"}})
        test::equal(*Zone::parse(rule)->next_change(moment(fmt::format("{}-01-01T00:00:00Z", year))),
                    moment(fmt::format("{}T00:00:00Z", change)));
    // Negative times, and a summer that never ends.
    test::equal(shown(*Zone::parse("<-02>2<-01>,M3.5.0/-1,M10.5.0/0"), "2026-03-29T01:00:00Z"),
                "2026-03-29T00:00:00-01:00 -01*");
    const Zone always = *Zone::parse("XXX3EDT4,0/0,J365/23");
    test::equal(shown(always, "2026-12-31T23:59:59Z"), "2026-12-31T19:59:59-04:00 EDT*");
    test::check(!always.next_change(moment("2026-01-01T00:00:00Z")));
    test::check(!Zone().next_change(moment("2026-01-01T00:00:00Z")));

    test::check(Zone::parse("").error().kind == text::ParseErrorKind::empty);
    for (Str wrong : std::initializer_list<Str>{
             "CET", "CE-1", "<CET-1", "<C>-1", "CET-25", "CET-1:60", "CET1x", "CET-1CEST,M3.5.0",
             "CET-1CEST,M13.5.0,M10.5.0", "CET-1CEST,M3.6.0,M10.5.0", "CET-1CEST,M3.0.0,M10.5.0",
             "CET-1CEST,M3.5.7,M10.5.0", "CET-1CEST,J0,J5", "CET-1CEST,J366,J5", "CET-1CEST,366,5",
             "CET-1CEST,M3.5.0/168,M10.5.0", "CET-1CEST,M3.5.0,M10.5.0,", "CET-1CEST,M3.5.0,M10.5.0/",
             "CET-00001", "AAA-24", "AAA24", "1ET-1", "CET--1"})
        if (Zone::parse(wrong))
            test::fail(wrong);
}};

static test::Case from_local{"from local time to a moment", [] {
    const Zone zone = *Zone::parse("CET-1CEST,M3.5.0,M10.5.0/3");
    struct {
        Str date, time;
        Kind kind;
        Str earlier, later, chosen;
    } cases[] = {
        {"2026-07-01", "12:00:00.25", Kind::once, "2026-07-01T10:00:00.25Z", "2026-07-01T10:00:00.25Z", "2026-07-01T10:00:00.25Z"},
        {"2026-03-29", "01:59:59", Kind::once, "2026-03-29T00:59:59Z", "2026-03-29T00:59:59Z", "2026-03-29T00:59:59Z"},
        {"2026-03-29", "02:30", Kind::skipped, "2026-03-29T00:30:00Z", "2026-03-29T01:30:00Z", "2026-03-29T01:30:00Z"},
        {"2026-03-29", "03:00", Kind::once, "2026-03-29T01:00:00Z", "2026-03-29T01:00:00Z", "2026-03-29T01:00:00Z"},
        {"2026-10-25", "02:00", Kind::twice, "2026-10-25T00:00:00Z", "2026-10-25T01:00:00Z", "2026-10-25T00:00:00Z"},
        {"2026-10-25", "03:00", Kind::once, "2026-10-25T02:00:00Z", "2026-10-25T02:00:00Z", "2026-10-25T02:00:00Z"},
    };
    for (auto& [date, time, kind, earlier, later, chosen] : cases) {
        auto moments = *zone.moments_of(*Date::parse(date), *TimeOfDay::parse(time));
        test::check(moments.kind == kind);
        test::equal(moments.earlier, moment(earlier));
        test::equal(moments.later, moment(later));
        test::equal(*zone.to_timestamp(*Date::parse(date), *TimeOfDay::parse(time)), moment(chosen));
    }
    for (Str date : std::initializer_list<Str>{"0000-01-01", "1677-01-01", "2262-12-31", "9999-12-31"})
        test::check(!zone.to_timestamp(*Date::parse(date), TimeOfDay()));
    // At both ends of what a Timestamp can be.
    for (i64 extreme : {min_of<i64>, max_of<i64>}) {
        const Timestamp t = Timestamp::from_unix_nanoseconds(extreme);
        (void)zone.at(t);
        (void)zone.next_change(t);
        (void)zone.to_timestamp(zone.at(t).date(), zone.at(t).time());
    }
}};

// A file of the database: some moments with the periods that begin then, and a rule.
struct Change {
    i64 time;
    u8 period;
};
static Vec<u8> make_file(Span<const Change> changes, Str rule, u8 version = '2', u32 leap_count = 0) {
    Vec<u8> file;
    auto number = [&](i64 value, int size) {
        for (int i = size - 1; i >= 0; i--)
            file.push(static_cast<u8>(value >> (8 * i)));
    };
    for (int size = 4; size <= (version >= '2' ? 8 : 4); size += 4) {
        for (u8 byte : bytes_of("TZif"))
            file.push(byte);
        file.push(version);
        for (int i = 0; i < 15; i++)
            file.push(0);
        number(0, 4);
        number(0, 4);
        number(leap_count, 4);
        number(static_cast<i64>(changes.size()), 4);
        number(2, 4);
        number(8, 4);
        for (const Change& change : changes)
            number(change.time, size);
        for (const Change& change : changes)
            file.push(change.period);
        number(3208, 4), number(0, 1), number(0, 1);  // 0:53:28
        number(7200, 4), number(1, 1), number(4, 1);
        for (u8 byte : bytes_of(Str("LMT\0SUM\0", 8)))
            file.push(byte);
        for (u32 i = 0; i < leap_count * (static_cast<u32>(size) + 4); i++)
            file.push(0);
    }
    if (version >= '2') {
        file.push('\n');
        for (u8 byte : bytes_of(rule))
            file.push(byte);
        file.push('\n');
    }
    return file;
}

static test::Case files{"Zone from a file", [] {
    const Change changes[] = {{0, 1}, {1000, 1}, {2000, 0}};
    for (u8 version : {u8(0), u8('2'), u8('3')}) {
        Zone zone = *Zone::from_tzif(make_file(changes, "", version));
        for (int i = 0; i < 2; i++) {
            test::equal(shown(zone, "1969-12-31T23:59:59Z"), "1970-01-01T00:52:59+00:53 LMT");
            test::equal(shown(zone, "1970-01-01T00:00:00Z"), "1970-01-01T02:00:00+02:00 SUM*");
            test::equal(shown(zone, "2200-01-01T00:00:00Z"), "2200-01-01T00:53:00+00:53 LMT");
            test::equal(*zone.next_change(Timestamp::from_unix_seconds(0)), Timestamp::from_unix_seconds(2000));
            test::check(!zone.next_change(Timestamp::from_unix_seconds(2000)));
            zone = zone.clone();
        }
    }
    const Vec<u8> good = make_file(changes, "CET-1CEST,M3.5.0,M10.5.0/3");
    const Zone zone = *Zone::from_tzif(good);
    test::equal(shown(zone, "2200-07-01T00:00:00Z"), "2200-07-01T02:00:00+02:00 CEST*");
    test::equal(zone.name(), "");

    auto is_invalid = [](Span<const u8> data) {
        auto result = Zone::from_tzif(data);
        return !result && result.error().kind == ZoneErrorKind::invalid;
    };
    for (usize size = 0; size < good.size(); size++)
        test::check(is_invalid(good.slice(0, size)));
    const Change back[] = {{5, 1}, {5, 0}}, unknown[] = {{5, 2}};
    test::check(is_invalid(make_file(back, "")));
    test::check(is_invalid(make_file(unknown, "")));
    test::check(is_invalid(make_file(changes, "nonsense")));
    test::check(is_invalid(make_file(changes, "", '2', 1)));
}};

static test::Case database{"zones of the system", [] {
    test::equal(shown(*Zone::find("UTC"), "2026-07-01T00:00:00Z"), "2026-07-01T00:00:00Z UTC");
    for (Str wrong : std::initializer_list<Str>{"", "Nowhere/City", "../zoneinfo/Europe/Berlin", "/etc/localtime",
                                                "Europe", "UTC/x", "a b"}) {
        auto zone = Zone::find(wrong);
        test::check(!zone && zone.error().kind == ZoneErrorKind::not_found);
        test::equal(zone.error().message(), "there is no such time zone");
    }
    test::check(bool(Zone::local()));
    test::equal(moment("2026-07-01T00:00:00Z").to_local().to_timestamp(), moment("2026-07-01T00:00:00Z"));
    auto zone = Zone::find("America/New_York");
    if (!zone)
        return;  // small systems have no database
    test::equal(zone->name(), "America/New_York");
    test::equal(shown(*zone, "1999-12-31T12:00:00Z"), "1999-12-31T07:00:00-05:00 EST");
    test::equal(shown(*zone, "2006-04-02T06:59:59Z"), "2006-04-02T01:59:59-05:00 EST");  // the rules before 2007
    test::equal(shown(*zone, "2006-04-02T07:00:00Z"), "2006-04-02T03:00:00-04:00 EDT*");
    test::equal(shown(*zone, "2100-07-01T12:00:00Z"), "2100-07-01T08:00:00-04:00 EDT*");
}};
