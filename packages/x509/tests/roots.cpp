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
