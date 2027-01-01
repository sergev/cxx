// Runs everything in certificates.cpp.
import core;
import collections;
import fmt;
import test;
import text;
import time;
import x509;

using collections::Map, collections::Vec;
using core::i64, core::Str, core::u8, core::usize;
using x509::Certificate, x509::ErrorKind, x509::Roots;

Str certificates();

static Vec<u8> bytes(Str hex) {
    Vec<u8> result;
    auto digit = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
    for (usize i = 0; i + 1 < hex.size(); i += 2)
        result.push(static_cast<u8>(digit(hex[i]) << 4 | digit(hex[i + 1])));
    return result;
}

static Str name_of(const x509::Result<void>& result) {
    if (result)
        return "good";
    switch (result.error().kind) {
    case ErrorKind::malformed: return "malformed";
    case ErrorKind::unsupported: return "unsupported";
    case ErrorKind::unknown_issuer: return "unknown_issuer";
    case ErrorKind::bad_signature: return "bad_signature";
    case ErrorKind::expired: return "expired";
    case ErrorKind::not_yet_valid: return "not_yet_valid";
    case ErrorKind::wrong_name: return "wrong_name";
    case ErrorKind::wrong_purpose: return "wrong_purpose";
    case ErrorKind::weak: return "weak";
    case ErrorKind::forbidden_name: return "forbidden_name";
    case ErrorKind::too_complex: return "too_complex";
    }
    return "?";
}

// Calls function(parts) for each line that starts with this word.
template <class F>
static void for_each_line(Str first, F&& function) {
    usize count = 0;
    for (Str line : text::split(certificates(), "\n")) {
        Vec<Str> parts;
        for (Str part : text::split(line, " "))
            parts.push(part);
        if (parts[0] != first)
            continue;
        function(parts);
        count++;
    }
    test::check(count > 0);
}

static Map<Str, Str> all_certificates() {
    Map<Str, Str> result;
    for_each_line("certificate", [&](const Vec<Str>& parts) { result.insert(parts[1], parts[2]); });
    return result;
}

static test::Case cases{"verify", [] {
    auto all = all_certificates();
    auto list = [&](Str names) {
        Vec<Certificate> result;
        if (names != "-")
            for (Str name : text::split(names, ","))
                result.push(*Certificate::parse(bytes(*all.find(name))));
        return result;
    };
    for_each_line("case", [&](const Vec<Str>& parts) {
        Roots roots;
        for (Certificate& root : list(parts[4]))
            roots.add(core::move(root));
        auto now = time::Timestamp::from_unix_seconds(*text::parse<i64>(parts[3]));
        auto result = x509::verify_server(list(parts[5]), roots, parts[2] == "-" ? "" : parts[2], now);
        if (name_of(result) != parts[1])
            test::fail(fmt::format("{} instead of {}: host {}, time {}, roots {}, chain {}",
                                   name_of(result), parts[1], parts[2], parts[3], parts[4], parts[5]));
    });
}};

static test::Case refused{"certificates that cannot be read", [] {
    auto all = all_certificates();
    for_each_line("refused", [&](const Vec<Str>& parts) {
        auto result = Certificate::parse(bytes(*all.find(parts[2])));
        Str name = result ? Str("good") : name_of(result.error());
        if (name != parts[1])
            test::fail(fmt::format("{} instead of {}: {}", name, parts[1], parts[2]));
    });
}};

// A certificate with any change is an error, and never more than that.
static test::Case damaged{"damaged certificates", [] {
    auto all = all_certificates();
    Roots roots;
    roots.add(*Certificate::parse(bytes(*all.find("root"))));
    auto now = time::Timestamp::from_unix_seconds(1798761600);
    usize readable = 0;
    for (Str name : {Str("direct"), Str("many")}) {
        const Vec<u8> good = bytes(*all.find(name));
        Str host = name == "direct" ? Str("good.example") : Str("one.example");
        for (usize size = 0; size < good.size(); size++)
            test::check(!Certificate::parse(good.slice(0, size)));
        for (usize i = 0; i < good.size(); i++) {
            for (u8 change : {0x01, 0x80, 0xff, 0x20}) {
                Vec<u8> bad = good.clone();
                bad[i] ^= change;
                auto certificate = Certificate::parse(bad);
                if (!certificate)
                    continue;
                readable++;
                Vec<Certificate> chain;
                chain.push(*core::move(certificate));
                // Checking a signature takes time, so not for all of them.
                if (i % 7 == 0)
                    test::check(!x509::verify_server(chain, roots, host, now));
            }
        }
    }
    test::check(readable > 100);
}};

static test::Case no_certificate{"no certificate", [] {
    test::panics([] { (void)x509::verify_server({}, Roots(), "x", time::Timestamp::now()); },
                 "there is no certificate");
}};
