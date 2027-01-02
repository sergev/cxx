// Reading private keys. These were made by OpenSSL, and only for this test.
import core;
import collections;
import crypto;
import test;
import text;
import x509;

using collections::Vec;
using core::Str, core::u8, core::usize;
using x509::KeyErrorKind;

static constexpr Str key_p256 = R"(
-----BEGIN PRIVATE KEY-----
MIGHAgEAMBMGByqGSM49AgEGCCqGSM49AwEHBG0wawIBAQQgj34nhJt3fprpXBcP
Grn2HzjpmL5Cr7yT4R60k040YiahRANCAAQBhh0vP6iApvrKHUoFdqwXDJaEjSoU
xvpsj0zdKaog69KA1Z/87nMOXctMMnUlEcQwBVfe8HzWjb77QaHN7MCY
-----END PRIVATE KEY-----
)";
static constexpr Str key_p256_old = R"(
-----BEGIN EC PRIVATE KEY-----
MHcCAQEEII9+J4Sbd36a6VwXDxq59h846Zi+Qq+8k+EetJNONGImoAoGCCqGSM49
AwEHoUQDQgAEAYYdLz+ogKb6yh1KBXasFwyWhI0qFMb6bI9M3SmqIOvSgNWf/O5z
Dl3LTDJ1JRHEMAVX3vB81o2++0GhzezAmA==
-----END EC PRIVATE KEY-----
)";
static constexpr Str key_p384 = R"(
-----BEGIN PRIVATE KEY-----
MIG2AgEAMBAGByqGSM49AgEGBSuBBAAiBIGeMIGbAgEBBDA5ZmYbHkJgDJzX1apb
UAvswTgyETIr/s0R9xKrwYgnZUZrRnZ0jwLesnuI0FdAJA+hZANiAAQw5XIuXbPf
VTbKakr5xtk98EEfbEWZ3KCExlhd/TfA2MV2EnD6U4G+e0piAnQf3Y6ArrI5Hytv
awKOcQgZQUgHnL8ImeelqA1g4EutKV3iFgGSLTQTFH67nAvTr+LQGS4=
-----END PRIVATE KEY-----
)";
static constexpr Str key_p384_old = R"(
-----BEGIN EC PRIVATE KEY-----
MIGkAgEBBDA5ZmYbHkJgDJzX1apbUAvswTgyETIr/s0R9xKrwYgnZUZrRnZ0jwLe
snuI0FdAJA+gBwYFK4EEACKhZANiAAQw5XIuXbPfVTbKakr5xtk98EEfbEWZ3KCE
xlhd/TfA2MV2EnD6U4G+e0piAnQf3Y6ArrI5HytvawKOcQgZQUgHnL8ImeelqA1g
4EutKV3iFgGSLTQTFH67nAvTr+LQGS4=
-----END EC PRIVATE KEY-----
)";
static constexpr Str key_p521 = R"(
-----BEGIN PRIVATE KEY-----
MIHuAgEAMBAGByqGSM49AgEGBSuBBAAjBIHWMIHTAgEBBEIAhYT+58kwLP8YdWHX
abSAIsU/hSBCA20ckssfzkv7Nq3+hs2cApf9T2YgN5zcF8mt/W3cMn6yQi97XZX9
U+TSNbyhgYkDgYYABABNKdjc6JvBjE+VX29PBmJgcQLS9IhERJtaYDZjvpXLUiwi
8Dm31KYACbu9gzChcAduG7rzMDvp10X1FyOMTHm7cAHiUNAGrNoF0+fBUWf26sh2
Sk+KzyFT7pSYk6tJmTeP0Lx6Sz0Eo9S0Sz94dsv/fYVx95p0yHZl7DU0Yw0mx5Ju
Nw==
-----END PRIVATE KEY-----
)";
static constexpr Str key_rsa = R"(
-----BEGIN PRIVATE KEY-----
MIIEvAIBADANBgkqhkiG9w0BAQEFAASCBKYwggSiAgEAAoIBAQDGDRyTtL6uk2+b
mJ9GDmZgt7ackNuBTl+4hB1C0DNfBCPta1LxBWuzx8624CIVFwuwW/0FBBwQcr1N
9FuTh7ctPj9qdOlbtf0mXuCVBPXUylfNd+AHu2rFooFBu4jyrU4ZLFtj44r3dFtl
3uCzhCPbnRpCCsOwYVfL7lb1K3+A7NzHdOffXjpjuJvrM5gmJpcUjJyqdaLk73Au
CfDD8PqtOPo7xNO8B7JCLSDOxvedcWMkZgKh30/t6wh8C0pArJhrPl7hc1j3VPsO
1cEJHFabaX4leLQXg2vMjpZVCNX/LdGIfySki086PeTi0lfivhT0n12q8Ecv/lhj
eS8tEAYPAgMBAAECggEADRs3BetTJxhorWJXP/qZ+dKOiiPn8tGt8fcEPLSsgaAz
hHWywnJ6YyZY3q9MchrZUi10PA2+kbQWJP+Dw+qaS6sv5Sqhesk7XHuw3wu5/P/6
+YTyVXCoqzWK2j+/21dusKnHzn9zZdbUaZRrSFX5TYJDB5XQx25ZsgwuwwDC6lQk
pXY7/Jp41+0HjjdJ9OcFmL4/Mh/y4ToANT0FQVERPUtXlwfXPdOSeGET0ZdYEerO
D5dKDHTFqSTehbfsNDdWMaLJVttByljlTdb0DrEFMZvvLc5I4Jr52d4dYRXZLqsQ
wKf0xRZtEMswuo4oBnwOirRCzd87TYiZ7dNf6xzR0QKBgQDlbs5VzHGOgfxUKkBE
loT8olIA53NT35a/B9tteih0ETyNVf1OsigjqpHrseBWv7VkzuYRqhEi1hoaod4Q
C7QjVEZFSlxDlQAOwqUUFFSDbz688AVHFrgErmO1CeWL3LKF9H90Pk8cCp30oLoX
FOKfr+UWJcA7TMswB36zLEv3eQKBgQDc/AtcuR4M9SmwGVK0LUsoibsdIH/MvO1q
EQlbEikt3tRLOu4MWRk1dt99cMTEU3EH0F+OhqlHAsVwRGYiSvSny6bhW8q5NROZ
yyRYVRumZJbYexNKH+kRAbfwoPMbl0gI8/5sokEH9x7vCJv3kqX6Y27uUpl1UtNU
XkM4gaMfxwKBgFkCGNheXTutIAhC7/Xr8yHTkz64jBxg5Kmt0anyN1l4CmbGkmQC
Z+IWXU/0DRV6gFPglI8LzGQYbb4hR/YvpC4EltJw28R4PLJ9Pu/AR11KPiusbk+6
958RTKtCcKRG9ZdUWFHvjl9Rmx/5bthfiN/srFJgSOh4jWdPsQ6vw7T5AoGAZ6fe
WIcIvoE9JborHhLk30YDu/zjlZDFOGx3W/2fzUFpiURCJw6gEYEKAhgkZAbTzRuD
xyIJQyLco/WhhtJsAk03oRvico+f+xLboIeDacBjNXY9rRZcx7pronaMslN62aBB
polRQcA8BVmfdziVnGaJwUaDbxIDyN5SX64Haz8CgYAnoc0rVwm4qGYhiK3A/ywW
0YQnwTQDRpiCSNzdzkwl9TzOAeC7vcFN2KJzYqrvaflqfU0TqznErQn1h14oTsdY
uWeLMlA0v09HPX3hr2djJrPrxvah2mOlB5+pOvVVijZHtdml8Ef2IAPVV2yEwWJP
sFwsT4RmVB6afWISknCyJw==
-----END PRIVATE KEY-----
)";
static constexpr Str key_ed25519 = R"(
-----BEGIN PRIVATE KEY-----
MC4CAQAwBQYDK2VwBCIEIJAlfDfkKhGvp5hSdtHNwTUACOc1QFDe69QKi9681dpl
-----END PRIVATE KEY-----
)";
static constexpr Str key_encrypted = R"(
-----BEGIN ENCRYPTED PRIVATE KEY-----
MIH0MF8GCSqGSIb3DQEFDTBSMDEGCSqGSIb3DQEFDDAkBBAlyjMPB53SxuAaCdXF
aCoyAgIIADAMBggqhkiG9w0CCQUAMB0GCWCGSAFlAwQBKgQQbjvZXSC7LEv5HT1S
LX67fQSBkKxTbj8Lzs2RXINF5AAGYrVhwmU6sHgzHAJugpFqlRhv6Nups3lKHB+V
fO3C+ikfvAiA6Zs6c2V9dZaQY0EbNgmJEf6QucgkmWzoZFpBO71O83QgFTbFcb0O
w0qj9bmF18Qj5hn1RsxXF0yLg6quvIH3ptdtRUg1PD2eTnZ1yB2iDA1Ye/h/45wx
RuhtNxyrcg==
-----END ENCRYPTED PRIVATE KEY-----
)";
static constexpr Str key_encrypted_old = R"(
-----BEGIN EC PRIVATE KEY-----
Proc-Type: 4,ENCRYPTED
DEK-Info: AES-128-CBC,877FCAE14809F453EEE1B0EBA8B67CEB

6rG6AXwkrXfhrA6EPoN+XCfv6LbK69E2tI9eIo+eQ7UYGpT5bsB0ZGF9aX6+sg7h
sggjzNpZyVZqeGvFBZEfAFBwSKwleb77uSa5WZLlnNSUk9R/Q1VVLWxbj4ezguI7
1VJB1wbXSopg69iQT505JpEmxv324z0Ie6dO2mlfhPY=
-----END EC PRIVATE KEY-----
)";

static core::Str end_of(const crypto::SigningKey& key, text::String& space) {
    space = text::to_hex(key.public_key().slice_from(key.public_key().size() - 32));
    return space;
}

static test::Case keys{"private keys", [] {
    text::String space;
    for (Str file : {key_p256, key_p256_old}) {
        auto key = x509::parse_private_key(core::bytes_of(file));
        test::check(key->group() == crypto::Group::p256);
        test::equal(end_of(*key, space),
                    "d280d59ffcee730e5dcb4c32752511c4300557def07cd68dbefb41a1cdecc098");
    }
    for (Str file : {key_p384, key_p384_old}) {
        auto key = x509::parse_private_key(core::bytes_of(file));
        test::check(key->group() == crypto::Group::p384);
        test::equal(end_of(*key, space),
                    "9cbf0899e7a5a80d60e04bad295de21601922d3413147ebb9c0bd3afe2d0192e");
    }
    // Other parts do not matter, such as certificates in the same file.
    test::check(bool(x509::parse_private_key(core::bytes_of(text::concat(
        "text\n-----BEGIN CERTIFICATE-----\nAAAA\n-----END CERTIFICATE-----\n", key_p256, key_p384)))));

    struct {
        Str file;
        KeyErrorKind kind;
    } wrong[] = {
        {"", KeyErrorKind::missing},
        {"-----BEGIN PUBLIC KEY-----\nAAAA\n-----END PUBLIC KEY-----\n", KeyErrorKind::missing},
        {key_p521, KeyErrorKind::unsupported},
        {key_rsa, KeyErrorKind::unsupported},
        {key_ed25519, KeyErrorKind::unsupported},
        {"-----BEGIN RSA PRIVATE KEY-----\nAAAA\n-----END RSA PRIVATE KEY-----\n", KeyErrorKind::unsupported},
        {key_encrypted, KeyErrorKind::encrypted},
        {key_encrypted_old, KeyErrorKind::encrypted},
        {"-----BEGIN PRIVATE KEY-----\nAAAA\n-----END PRIVATE KEY-----\n", KeyErrorKind::malformed},
        {"-----BEGIN PRIVATE KEY-----\nA*AA\n-----END PRIVATE KEY-----\n", KeyErrorKind::malformed},
        {key_p256.slice(0, 100), KeyErrorKind::malformed},
    };
    for (auto& [file, kind] : wrong)
        test::check(x509::parse_private_key(core::bytes_of(file)).error().kind == kind);
}};

static text::String to_pem(core::Span<const u8> data, Str label) {
    constexpr Str digits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    text::String result = text::concat("-----BEGIN ", label, "-----\n");
    for (usize i = 0; i < data.size(); i += 3) {
        const usize count = core::min(data.size() - i, 3);
        core::u32 bits = 0;
        for (usize k = 0; k < 3; k++)
            bits = bits << 8 | (k < count ? data[i + k] : 0u);
        for (usize k = 0; k < 4; k++)
            result.push(k <= count ? digits[bits >> (18 - 6 * k) & 63] : '=');
    }
    result.append(text::concat("\n-----END ", label, "-----\n"));
    return result;
}

// Every change of a bit is noticed, since the key for everybody must fit.
static test::Case damaged{"private keys: damaged", [] {
    struct {
        Str file, label;
    } files[] = {{key_p256, "PRIVATE KEY"}, {key_p384_old, "EC PRIVATE KEY"}};
    for (auto& [file, label] : files) {
        Vec<u8> key = (*x509::decode_pem(core::bytes_of(file), label))[0].clone();
        test::check(bool(x509::parse_private_key(core::bytes_of(to_pem(key, label)))));
        usize good = 0;
        for (usize i = 0; i < key.size(); i++) {
            key[i] ^= 1;
            good += bool(x509::parse_private_key(core::bytes_of(to_pem(key, label))));
            key[i] ^= 1;
        }
        test::equal(good, label == "PRIVATE KEY" ? 1u : 0u);  // the version can be 0 or 1
        key.push(0);
        test::check(!x509::parse_private_key(core::bytes_of(to_pem(key, label))));
        key.truncate(key.size() - 2);
        test::check(!x509::parse_private_key(core::bytes_of(to_pem(key, label))));
    }
}};
