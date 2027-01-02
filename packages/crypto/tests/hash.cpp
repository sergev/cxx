import core;
import collections;
import crypto;
import test;
import text;

using collections::Vec;
using core::Str, core::u8, core::usize;
using crypto::Engine, crypto::HashKind;

static text::String hex(core::Span<const u8> bytes) {
    text::String result;
    for (u8 b : bytes) {
        result.push("0123456789abcdef"[b >> 4]);
        result.push("0123456789abcdef"[b & 15]);
    }
    return result;
}

static text::String hash(HashKind kind, Str text) {
    const auto result = crypto::hash(kind, core::bytes_of(text));
    test::check(crypto::Hasher(kind, Engine::portable).add(text).finish() == result);
    return hex(result.bytes());
}

static test::Case known{"hash: known results", [] {
    test::equal(hash(HashKind::sha256, ""),
                "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    test::equal(hash(HashKind::sha256, "abc"),
                "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    test::equal(hash(HashKind::sha256, "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
                "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    test::equal(hash(HashKind::sha384, "abc"),
                "cb00753f45a35e8bb5a03d699ac65007272c32ab0eded1631a8b605a43ff5bed"
                "8086072ba1e7cc2358baeca134c825a7");
    Str longer = "abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmn"
                 "hijklmnoijklmnopjklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu";
    test::equal(hash(HashKind::sha384, longer),
                "09330c33f71147e83d192fc782cd1b4753111b173b3b05d22fa08086e3b0f712"
                "fcc7c71a557e2db966c3e9fa91746039");
    test::equal(hash(HashKind::sha512, "abc"),
                "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a"
                "2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f");
    test::equal(hash(HashKind::sha512, longer),
                "8e959b75dae313da8cf4f72814fc143f8f7779c6eb9f7fa17299aeadb6889018"
                "501d289e4900f7e4331b99dec4b5433ac7d329eeb6dd26545e96e55b874be909");
    text::String million;
    for (int i = 0; i < 1000000; i++)
        million.push('a');
    test::equal(hash(HashKind::sha256, million),
                "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    test::equal(hash(HashKind::sha384, million),
                "9d0e1809716474cb086e834e310a4a1ced149e9c00f248527972cec5704c2a5b"
                "07b8b3dc38ecc4ebae97ddd87f3d8985");
}};

static test::Case pieces{"hash: data in pieces", [] {
    Vec<u8> data;
    for (int i = 0; i < 300; i++)
        data.push(static_cast<u8>(i * 7));
    for (HashKind kind : {HashKind::sha256, HashKind::sha384, HashKind::sha512}) {
        for (usize size = 0; size <= 300; size++) {
            auto whole = crypto::hash(kind, data.slice(0, size));
            test::equal(whole.size(), crypto::digest_size(kind));
            crypto::Hasher portable(kind, Engine::portable);
            test::check(portable.add(data.slice(0, size)).finish() == whole);
            for (usize step : {1, 13, 64, 129}) {
                crypto::Hasher hasher(kind);
                for (usize at = 0; at < size; at += step)
                    hasher.add(data.slice(at, core::min(at + step, size)));
                test::check(hasher.finish() == whole);
                test::check(hasher.finish() == whole);  // asking does not change it
            }
        }
    }
}};

static test::Case secrets{"secret", [] {
    const u8 a[] = {1, 2, 3}, b[] = {1, 2, 4}, c[] = {1, 2};
    test::check(crypto::is_same_secret(a, a));
    test::check(!crypto::is_same_secret(a, b));
    test::check(!crypto::is_same_secret(a, c));
    test::check(crypto::is_same_secret({}, {}));
    crypto::Secret<4> secret(a);
    test::check(secret.bytes() == core::Span<const u8>(a));
    test::panics([&] { secret.resize(5); }, "too long");
    u8 erased[] = {1, 2, 3};
    crypto::erase(erased);
    test::check(erased[0] == 0 && erased[1] == 0 && erased[2] == 0);
}};
