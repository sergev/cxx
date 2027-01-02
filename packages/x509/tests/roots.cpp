import core;
import collections;
import fs;
import test;
import text;
import x509;

using core::Str, core::u8, core::usize;
using x509::Roots;

static auto decode(Str text) { return x509::decode_pem(core::bytes_of(text), "X"); }

static test::Case pem{"PEM", [] {
    auto parts = *decode("text\n-----BEGIN X-----\nAAEC\nAwQ=\n-----END X-----\n-----BEGIN Y-----\n?\n"
                         "-----END Y-----\n-----BEGIN X-----\r\n/+8=\r\n-----END X-----");
    test::equal(parts.size(), 2);
    test::equal(parts[0].size(), 5);
    for (usize i = 0; i < 5; i++)
        test::equal(parts[0][i], i);
    test::equal(parts[1].size(), 2);
    test::equal(parts[1][0], 0xff);
    test::equal(parts[1][1], 0xef);
    test::equal(decode("nothing")->size(), 0);
    test::equal((*decode("-----BEGIN X----------END X-----"))[0].size(), 0);
    for (Str bad : {Str("-----BEGIN X-----\nAAEC"), Str("-----BEGIN X-----\nAAE\n-----END X-----"),
                    Str("-----BEGIN X-----\nA===\n-----END X-----"),
                    Str("-----BEGIN X-----\nAA=A\n-----END X-----"),
                    Str("-----BEGIN X-----\nAA-_\n-----END X-----"),
                    Str("-----BEGIN X-----\n====\n-----END X-----")})
        test::check(!decode(bad));
}};

static test::Case system_roots{"roots of the system", [] {
    auto roots = Roots::load_system();
    test::check(bool(roots));
    test::check(roots->certificates().size() > 20);
    for (const auto& root : roots->certificates())
        test::check(!root.subject().is_empty());
}};

static test::Case files{"files with roots", [] {
    test::check(text::starts_with(Roots::load("/no/such/file").error().message(),
                                  "cannot read '/no/such/file': "));
    auto directory = *fs::TemporaryDirectory::create();
    auto file = fs::join(directory.path(), "roots.pem");
    test::check(bool(fs::write_text(file, "-----BEGIN CERTIFICATE-----\nAAAA\n-----END CERTIFICATE-----\n")));
    test::check(text::starts_with(Roots::load(file).error().message(), "there are no certificates in"));
    test::check(bool(fs::write_text(file, "-----BEGIN CERTIFICATE-----\nAAAA\n")));
    test::check(text::contains(Roots::load(file).error().message(), "is not a valid file"));
}};

// The certificate "root" of certificates.cpp
static constexpr Str good =
    "-----BEGIN CERTIFICATE-----\n"
    "MIIBTzCB9qADAgECAgEBMAoGCCqGSM49BAMCMB4xDTALBgNVBAoMBFRlc3QxDTAL\n"
    "BgNVBAMMBHJvb3QwIBcNMjAwMTAxMDAwMDAwWhgPMjEyMDAxMDEwMDAwMDBaMB4x\n"
    "DTALBgNVBAoMBFRlc3QxDTALBgNVBAMMBHJvb3QwWTATBgcqhkjOPQIBBggqhkjO\n"
    "PQMBBwNCAASdw5zkL1jG6MFU3o6wb92l+wDHSRbMlp16MkpRCisrBlrv565hHYs0\n"
    "yGP+i7xCS5KxmAgDc+M9QK8KdUyTMIRKoyMwITAPBgNVHRMBAf8EBTADAQH/MA4G\n"
    "A1UdDwEB/wQEAwIABjAKBggqhkjOPQQDAgNIADBFAiEAqJQJrVygY1qVfSIVa/DG\n"
    "lYMJXxhsDozc14W6XMzUfU4CIEmjEzs+MsUxki+g0sK72Z5RlA9lQcI7wT22EzJN\n"
    "3til\n"
    "-----END CERTIFICATE-----\n";

static test::Case damaged{"roots: damaged parts", [] {
    auto count = [](Str first, Str second, Str third) {
        auto roots = Roots::parse(core::bytes_of(text::concat(first, second, third)), "test");
        return roots ? roots->certificates().size() : 0;
    };
    test::equal(count(good, "", ""), 1);
    for (Str bad : {Str("-----BEGIN CERTIFICATE-----\n?\n-----END CERTIFICATE-----\n"),
                    Str("-----BEGIN CERTIFICATE-----\nAAE\n-----END CERTIFICATE-----\n"),
                    Str("-----BEGIN CERTIFICATE-----\nAAAA\n-----END CERTIFICATE-----\n")}) {
        test::equal(count(good, bad, ""), 1);
        test::equal(count(bad, good, ""), 1);
        test::equal(count(good, bad, good), 2);
        test::check(text::starts_with(Roots::parse(core::bytes_of(bad), "test").error().message(),
                                      "there are no certificates in"));
    }
    // If the end is missing, the next one is still found. But a file that was cut is an error.
    constexpr Str no_end = "-----BEGIN CERTIFICATE-----\nAAAA\n";
    test::equal(count(no_end, good, ""), 1);
    test::equal(count(good, no_end, good), 2);
    test::check(!Roots::parse(core::bytes_of(text::concat(good, no_end)), "test"));
}};
