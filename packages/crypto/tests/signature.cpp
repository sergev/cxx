// Runs everything in vectors.cpp.
import core;
import collections;
import crypto;
import fmt;
import test;
import text;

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
