// Runs everything in vectors.cpp.
import core;
import collections;
import crypto;
import fmt;
import test;
import text;
import thread;

using collections::Vec;
using core::Str, core::u8, core::usize;
using crypto::Group, crypto::HashKind, crypto::KeyPair;

Str vectors();

static Vec<u8> bytes(Str hex) {
    Vec<u8> result;
    auto digit = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
    for (usize i = 0; i + 1 < hex.size(); i += 2)
        result.push(static_cast<u8>(digit(hex[i]) << 4 | digit(hex[i + 1])));
    return result;
}

static Group group_of(Str name) {
    return name == "x25519" ? Group::x25519
           : name == "p256" ? Group::p256
           : name == "p384" ? Group::p384
                            : Group::x25519_mlkem768;
}

static Vec<Vec<Str>> lines_with(std::initializer_list<Str> names) {
    Vec<Vec<Str>> result;
    for (Str line : text::split(vectors(), "\n")) {
        Vec<Str> parts;
        for (Str part : text::split(line, " "))
            parts.push(part);
        for (Str name : names)
            if (parts[0] == name)
                result.push(parts.clone());
    }
    test::check(!result.is_empty());
    return result;
}

static test::Case signatures{"signature", [] {
    usize count = 0;
    for (const auto& parts : lines_with({"good", "bad"})) {
        HashKind kind = parts[2] == "sha256"   ? HashKind::sha256
                        : parts[2] == "sha384" ? HashKind::sha384
                                               : HashKind::sha512;
        Vec<u8> key = bytes(parts[3]), exponent = bytes(parts[4]), signature = bytes(parts[6]);
        crypto::Digest digest(bytes(parts[5]));
        bool is_good = parts[1] == "pkcs1"
                           ? crypto::verify_rsa_pkcs1({key, exponent}, kind, digest, signature)
                       : parts[1] == "pss"
                           ? crypto::verify_rsa_pss({key, exponent}, kind, digest, signature)
                           : crypto::verify_ecdsa(group_of(parts[1]), key, digest, signature);
        count++;
        if (is_good != (parts[0] == "good"))
            test::fail(fmt::format("signature {} should be {}: {} {}", count, parts[0], parts[1],
                                   parts[6]));
    }
}};

static test::Case exchange{"exchange", [] {
    for (const auto& parts : lines_with({"exchange"})) {
        auto pair = KeyPair::from_secret(group_of(parts[1]), bytes(parts[2]));
        test::check(bool(pair));
        test::check(crypto::is_same_secret(bytes(parts[4]), pair->public_key()));
        auto shared = pair->agree(bytes(parts[3]));
        test::check(shared && crypto::is_same_secret(bytes(parts[5]), shared->bytes()));
    }
    for (const auto& parts : lines_with({"no-exchange"}))
        test::check(!KeyPair::create(group_of(parts[1])).agree(bytes(parts[2])));
    for (const auto& parts : lines_with({"no-secret"}))
        test::check(!KeyPair::from_secret(group_of(parts[1]), bytes(parts[2])));
    for (Group group : {Group::x25519, Group::p256, Group::p384}) {
        auto a = KeyPair::create(group), b = KeyPair::create(group);
        test::check(!(a.public_key() == b.public_key()));
        test::check(a.agree(b.public_key())->bytes() == b.agree(a.public_key())->bytes());
    }
}};

static test::Case hybrid{"X25519MLKEM768: wrong answers", [] {
    auto pair = KeyPair::create(Group::x25519_mlkem768);
    test::equal(crypto::name(pair.group()), "X25519MLKEM768");
    test::equal(pair.public_key().size(), 1216);
    test::check(!(pair.public_key() == KeyPair::create(pair.group()).public_key()));
    test::check(!pair.agree(pair.public_key()));  // this is not an answer
    Vec<u8> answer = Vec<u8>::filled(1120, 9);
    test::check(!pair.agree(answer.slice(0, 1119)));
    // ML-KEM has no errors: a wrong answer gives a secret that only depends on it and the key.
    auto shared = pair.agree(answer);
    test::check(shared && shared->size() == 64);
    test::check(crypto::is_same_secret(shared->bytes(), pair.agree(answer)->bytes()));
    answer[0] ^= 1;
    auto other = pair.agree(answer);
    test::check(!(other->bytes().slice(0, 32) == shared->bytes().slice(0, 32)));
    test::check(other->bytes().slice(32, 64) == shared->bytes().slice(32, 64));
    // The part with X25519 is checked as usual.
    for (usize i = 1088; i < 1120; i++)
        answer[i] = 0;
    test::check(!pair.agree(answer));

    const Vec<u8> seed = Vec<u8>::filled(96, 1);
    test::check(!KeyPair::from_secret(Group::x25519_mlkem768, seed.slice(0, 95)));
    const auto digest = crypto::hash(HashKind::sha256, seed);
    test::check(!crypto::verify_ecdsa(Group::x25519_mlkem768, pair.public_key(), digest, seed));
}};

// RFC 7748, section 5.2
static test::Case x25519{"X25519 many times", [] {
    Vec<u8> secret = bytes("0900000000000000000000000000000000000000000000000000000000000000");
    Vec<u8> point = secret.clone();
    for (int i = 1; i <= 1000; i++) {
        auto result = KeyPair::from_secret(Group::x25519, secret)->agree(point);
        point = core::move(secret);
        secret = {};
        secret.append(result->bytes());
        if (i == 1)
            test::check(secret ==
                        bytes("422c8e7a6227d7bca1350b3e2bb7279f7897b87bb6854b783c60e80311ae3079"));
    }
    test::check(secret == bytes("684cf59ba83309552800ef566f2f4d3c1c3887c49360e3875f2eb94d99532c51"));
}};

static test::Case chacha20{"ChaCha20-Poly1305 of Python", [] {
    for (const auto& parts : lines_with({"chacha20_poly1305"})) {
        auto part = [&](usize i) { return parts[i] == "-" ? Vec<u8>() : bytes(parts[i]); };
        crypto::Cipher cipher(crypto::CipherKind::chacha20_poly1305, part(1));
        Vec<u8> data = part(4), tag = Vec<u8>::filled(16, 0);
        cipher.seal(part(2), part(3), data, tag);
        test::check(data == part(5));
        test::check(tag == part(6));
    }
}};

static HashKind hash_of(Str name) {
    return name == "sha256" ? HashKind::sha256 : name == "sha384" ? HashKind::sha384 : HashKind::sha512;
}

// Without optimization, signatures take long.
static constexpr usize threads = 4;

static test::Case signing{"signing", [] {
    // RFC 6979, section A.2.5
    auto known = *crypto::SigningKey::from_secret(
        Group::p256, bytes("c9afa9d845ba75166b5c215767b1d6934e50c3db36e89b127b8a622b120f6721"));
    test::check(crypto::is_same_secret(
        known.public_key().slice(1, 33),
        bytes("60fed4ba255a9d31c961eb74c6356d68c049b8923b61fa6ce669622e60f29fb6")));
    const auto digest = crypto::hash(HashKind::sha256, core::bytes_of("sample"));
    const auto signature = known.sign(HashKind::sha256, digest);
    test::check(crypto::is_same_secret(
        signature.bytes(),
        bytes("3046022100efd48b2aacb6a8fd1140dd9cd45e81d69d2c877b56aaf991c34d0ea84eaf3716"
              "022100f7cb1c942d657c41d436c7a1b6e29f65f3e900dbb9aff4064dc4ab2f843acda8")));

    // The same signatures as OpenSSL
    const auto lines = lines_with({"signed"});
    thread::parallel(threads, [&](usize first) {
        for (usize i = first; i < lines.size(); i += threads) {
            const auto& parts = lines[i];
            auto key = *crypto::SigningKey::from_secret(group_of(parts[1]), bytes(parts[3]));
            const auto own = key.sign(hash_of(parts[2]), crypto::Digest(bytes(parts[4])));
            test::check(crypto::is_same_secret(own.bytes(), bytes(parts[5])));
        }
    });

    for (const auto& parts : lines_with({"no-secret"}))
        test::check(!crypto::SigningKey::from_secret(group_of(parts[1]), bytes(parts[2])));
    test::check(!crypto::SigningKey::from_secret(Group::x25519, Vec<u8>::filled(32, 1)));
    test::panics([&] { (void)known.sign(HashKind::sha384, digest); },
                 "the hash has another size than its kind");
}};

// All sizes of the numbers in a signature, and keys at the edge
static test::Case many_signatures{"signing: many", [] {
    for (Group group : {Group::p256, Group::p384}) {
        const usize size = group == Group::p256 ? 32 : 48;
        usize shortest[threads];  // in each thread
        thread::parallel(threads, [&](usize first) {
            shortest[first] = 1000;
            for (usize i = 1 + first; i <= 40; i += threads) {
                Vec<u8> secret = Vec<u8>::filled(size, 0);
                secret[size - 1] = static_cast<u8>(i);  // the smallest keys
                if (i % 2)
                    secret[i % (size - 1)] = static_cast<u8>(i);
                auto key = *crypto::SigningKey::from_secret(group, secret);
                for (HashKind kind : {HashKind::sha256, HashKind::sha384, HashKind::sha512}) {
                    const auto digest = crypto::hash(kind, secret);
                    const auto signature = key.sign(kind, digest);
                    test::check(crypto::verify_ecdsa(group, key.public_key(), digest, signature.bytes()));
                    shortest[first] = core::min(shortest[first], signature.bytes().size());
                }
            }
        });
        for (usize i = 1; i < threads; i++)
            shortest[0] = core::min(shortest[0], shortest[i]);
        test::check(shortest[0] < 2 * size + 7);  // some numbers begin with a zero
        // The largest hash is more than the order of the curve.
        auto key = *crypto::SigningKey::from_secret(group, Vec<u8>::filled(size, 7));
        for (u8 byte : {u8(0), u8(0xff)}) {
            const crypto::Digest digest(Vec<u8>::filled(64, byte));
            const auto signature = key.sign(HashKind::sha512, digest);
            test::check(crypto::verify_ecdsa(group, key.public_key(), digest, signature.bytes()));
        }
    }
}};

static test::Case answers{"exchange: the second side", [] {
    for (Group group : {Group::x25519, Group::p256, Group::p384, Group::x25519_mlkem768}) {
        for (int i = 0; i < 5; i++) {
            auto first = KeyPair::create(group);
            auto second = crypto::KeyAnswer::create(group, first.public_key());
            auto other = crypto::KeyAnswer::create(group, first.public_key());
            test::check(!(second->public_key() == other->public_key()));
            test::check(crypto::is_same_secret(first.agree(second->public_key())->bytes(),
                                               second->shared().bytes()));
        }
        test::check(!crypto::KeyAnswer::create(group, {}));
        test::check(!crypto::KeyAnswer::create(group, Vec<u8>::filled(1215, 1)));
        const Vec<u8> zeros = Vec<u8>::filled(KeyPair::create(group).public_key().size(), 0);
        test::check(!crypto::KeyAnswer::create(group, zeros));
    }
    for (const auto& parts : lines_with({"no-exchange"}))
        test::check(!crypto::KeyAnswer::create(group_of(parts[1]), bytes(parts[2])));
    // Each of the 768 numbers in a key for ML-KEM must be less than 3329 = 0xd01.
    const auto good = KeyPair::create(Group::x25519_mlkem768);
    for (usize i : {usize(0), usize(1), usize(1150), usize(1151)}) {
        Vec<u8> key;
        key.append(good.public_key());
        if (i % 3 == 0) {
            key[i] = 1;
            key[i + 1] = static_cast<u8>((key[i + 1] & 0xf0) | 0xd);
        } else {
            key[i] |= 0xf0;
            key[i + 1] = 0xff;
        }
        test::check(!crypto::KeyAnswer::create(Group::x25519_mlkem768, key));
    }
}};
