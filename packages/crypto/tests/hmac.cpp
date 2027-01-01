import core;
import collections;
import crypto;
import test;

using collections::Vec;
using core::Str, core::u8, core::usize;
using crypto::HashKind;

static Vec<u8> bytes(Str hex) {
    Vec<u8> result;
    auto digit = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
    for (usize i = 0; i + 1 < hex.size(); i += 2)
        result.push(static_cast<u8>(digit(hex[i]) << 4 | digit(hex[i + 1])));
    return result;
}

static void check_hmac(HashKind kind, Str key, Str data, Str result) {
    test::check(crypto::Hmac(kind, bytes(key)).add(bytes(data)).finish() ==
                crypto::Digest(bytes(result)));
}

// RFC 4231
static test::Case hmac{"HMAC", [] {
    Str key = "4a656665", data = "7768617420646f2079612077616e7420666f72206e6f7468696e673f";
    check_hmac(HashKind::sha256, key, data,
               "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");
    check_hmac(HashKind::sha384, key, data,
               "af45d2e376484031617f78d2b58a6b1b9c7ef464f5a01b47e42ec3736322445e"
               "8e2240ca5e69e2c78b3239ecfab21649");
    check_hmac(HashKind::sha512, key, data,
               "164b7a7bfcf819e2e395fbe73b56e0a387bd64222e831fd610270cd7ea250554"
               "9758bf75c05a994a6d034f65f8f0e6fdcaeab1a34d4a6b4b636e070a38bce737");
    // A key that is longer than a block
    Vec<u8> long_key = Vec<u8>::filled(131, 0xaa);
    test::check(crypto::Hmac(HashKind::sha256, long_key)
                    .add("Test Using Larger Than Block-Size Key - Hash Key First")
                    .finish() ==
                crypto::Digest(bytes(
                    "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54")));
    test::check(crypto::Hmac(HashKind::sha384, long_key)
                    .add("Test Using Larger Than Block-Size Key - Hash Key First")
                    .finish() ==
                crypto::Digest(bytes("4ece084485813e9088d2c63a041bc5b44f9ef1012a2b588f"
                                     "3cd11f05033ac4c60c2ef6ab4030fe8296248df163f44952")));
}};

static void check_hkdf(Str secret, Str salt, Str info, Str result) {
    Vec<u8> expected = bytes(result), output = Vec<u8>::filled(expected.size(), 0);
    auto key = crypto::hkdf_extract(HashKind::sha256, bytes(salt), bytes(secret));
    crypto::hkdf_expand(HashKind::sha256, key.bytes(), bytes(info), output);
    test::check(output == expected);
}

// RFC 5869
static test::Case hkdf{"HKDF", [] {
    check_hkdf("0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b", "000102030405060708090a0b0c",
               "f0f1f2f3f4f5f6f7f8f9",
               "3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b88718"
               "5865");
    check_hkdf("0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b", "", "",
               "8da4e775a563c18f715f802a063c5a31b8a11f5c5ee1879ec3454e5f3c738d2d9d201395faa4b61a"
               "96c8");
    Vec<u8> too_much = Vec<u8>::filled(255 * 32 + 1, 0);
    test::panics([&] { crypto::hkdf_expand(HashKind::sha256, {}, {}, too_much); }, "too long");
    crypto::hkdf_expand(HashKind::sha256, {}, {}, too_much.slice(0, 255 * 32));
}};

static void check_tls12(HashKind kind, Str secret, Str seed, Str result) {
    Vec<u8> expected = bytes(result), all = bytes(seed), key = bytes(secret);
    for (usize split : {usize(0), usize(5), all.size()}) {
        Vec<u8> output = Vec<u8>::filled(expected.size(), 0);
        crypto::tls12_expand(kind, key, "test label", all.slice(0, split),
                             all.slice(split, all.size()), output);
        test::check(output == expected);
    }
}

// https://www.ietf.org/mail-archive/web/tls/current/msg03416.html
static test::Case tls12{"the function of TLS 1.2", [] {
    check_tls12(HashKind::sha256, "9bbe436ba940f017b17652849a71db35", "a0ba9f936cda311827a6f796ffd5198c",
                "e3f229ba727be17b8d122620557cd453c2aab21d07c3d495329b52d4e61edb5a6b301791e90d"
                "35c9c9a46b4e14baf9af0fa022f7077def17abfd3797c0564bab4fbc91666e9def9b97fce34f"
                "796789baa48082d122ee42c5a72e5a5110fff70187347b66");
    check_tls12(HashKind::sha384, "b80b733d6ceefcdc71566ea48e5567df", "cd665cf6a8447dd6ff8b27555edb7465",
                "7b0c18e9ced410ed1804f2cfa34a336a1c14dffb4900bb5fd7942107e81c83cde9ca0faa60be"
                "9fe34f82b1233c9146a0e534cb400fed2700884f9dc236f80edd8bfa961144c9e8d792eca722"
                "a7b32fc3d416d473ebc2c5fd4abfdad05d9184259b5bf8cd4d90fa0d31e2dec479e4f1a26066"
                "f2eea9a69236a3e52655c9e9aee691c8f3a26854308d5eaa3be85e0990703d73e56f");
}};
