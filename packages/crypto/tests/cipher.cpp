import core;
import collections;
import crypto;
import test;

using collections::Vec;
using core::Span, core::Str, core::u8, core::usize;
using crypto::CipherKind, crypto::Engine;

static Vec<u8> bytes(Str hex) {
    Vec<u8> result;
    auto digit = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
    for (usize i = 0; i + 1 < hex.size(); i += 2)
        result.push(static_cast<u8>(digit(hex[i]) << 4 | digit(hex[i + 1])));
    return result;
}

namespace {

struct Example {
    Str key, data, extra, nonce, encrypted, tag;
};

// From the specification of GCM
constexpr Example gcm[] = {
    {"00000000000000000000000000000000",
     "",
     "",
     "000000000000000000000000",
     "",
     "58e2fccefa7e3061367f1d57a4e7455a"},
    {"00000000000000000000000000000000",
     "00000000000000000000000000000000",
     "",
     "000000000000000000000000",
     "0388dace60b6a392f328c2b971b2fe78",
     "ab6e47d42cec13bdf53a67b21257bddf"},
    {"feffe9928665731c6d6a8f9467308308",
     "d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a721c3c0c95956809532fcf0e24"
     "49a6b525b16aedf5aa0de657ba637b391aafd255",
     "",
     "cafebabefacedbaddecaf888",
     "42831ec2217774244b7221b784d0d49ce3aa212f2c02a4e035c17e2329aca12e21d514b25466931c7d8f6a5a"
     "ac84aa051ba30b396a0aac973d58e091473f5985",
     "4d5c2af327cd64a62cf35abd2ba6fab4"},
    {"feffe9928665731c6d6a8f9467308308",
     "d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a721c3c0c95956809532fcf0e24"
     "49a6b525b16aedf5aa0de657ba637b39",
     "feedfacedeadbeeffeedfacedeadbeefabaddad2",
     "cafebabefacedbaddecaf888",
     "42831ec2217774244b7221b784d0d49ce3aa212f2c02a4e035c17e2329aca12e21d514b25466931c7d8f6a5a"
     "ac84aa051ba30b396a0aac973d58e091",
     "5bc94fbc3221a5db94fae95ae7121a47"},
    {"0000000000000000000000000000000000000000000000000000000000000000",
     "",
     "",
     "000000000000000000000000",
     "",
     "530f8afbc74536b9a963b4f1c4cb738b"},
    {"0000000000000000000000000000000000000000000000000000000000000000",
     "00000000000000000000000000000000",
     "",
     "000000000000000000000000",
     "cea7403d4d606b6e074ec5d3baf39d18",
     "d0d1c8a799996bf0265b98b5d48ab919"},
    {"feffe9928665731c6d6a8f9467308308feffe9928665731c6d6a8f9467308308",
     "d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a721c3c0c95956809532fcf0e24"
     "49a6b525b16aedf5aa0de657ba637b391aafd255",
     "",
     "cafebabefacedbaddecaf888",
     "522dc1f099567d07f47f37a32a84427d643a8cdcbfe5c0c97598a2bd2555d1aa8cb08e48590dbb3da7b08b10"
     "56828838c5f61e6393ba7a0abcc9f662898015ad",
     "b094dac5d93471bdec1a502270e3cc6c"},
    {"feffe9928665731c6d6a8f9467308308feffe9928665731c6d6a8f9467308308",
     "d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a721c3c0c95956809532fcf0e24"
     "49a6b525b16aedf5aa0de657ba637b39",
     "feedfacedeadbeeffeedfacedeadbeefabaddad2",
     "cafebabefacedbaddecaf888",
     "522dc1f099567d07f47f37a32a84427d643a8cdcbfe5c0c97598a2bd2555d1aa8cb08e48590dbb3da7b08b10"
     "56828838c5f61e6393ba7a0abcc9f662",
     "76fc6ece0f4e1768cddf8853bb2d551b"}};

// RFC 8439, section 2.8.2
constexpr Example chacha20 = {
    "808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9f",
    "4c616469657320616e642047656e746c656d656e206f662074686520636c6173"
    "73206f66202739393a204966204920636f756c64206f6666657220796f75206f"
    "6e6c79206f6e652074697020666f7220746865206675747572652c2073756e73"
    "637265656e20776f756c642062652069742e",
    "50515253c0c1c2c3c4c5c6c7", "070000004041424344454647",
    "d31a8d34648e60db7b86afbc53ef7ec2a4aded51296e08fea9e2b5a736ee62d6"
    "3dbea45e8ca9671282fafb69da92728b1a71de0a9e060b2905d6a5b67ecd3b36"
    "92ddbd7f2d778b8c9803aee328091b58fab324e4fad675945585808b4831d7bc"
    "3ff4def08e4b7a9de576d26586cec64b6116",
    "1ae10b594f09e26a7e902ecbd0600691"};

}  // namespace

static void check(CipherKind kind, const Example& example, Engine engine) {
    Vec<u8> nonce = bytes(example.nonce), extra = bytes(example.extra), data = bytes(example.data);
    Vec<u8> encrypted = bytes(example.encrypted), tag = Vec<u8>::filled(16, 0);
    crypto::Cipher cipher(kind, bytes(example.key), engine);
    Vec<u8> buffer = data.clone();
    cipher.seal(nonce, extra, buffer, tag);
    test::check(buffer == encrypted);
    test::check(tag == bytes(example.tag));
    test::check(cipher.open(nonce, extra, buffer, tag));
    test::check(buffer == data);

    // Every change is noticed, and leaves the data as they are.
    auto refuses = [&](Vec<u8>& changed) {
        for (usize i = 0; i < changed.size(); i++) {
            changed[i] ^= 1 << i % 8;
            Vec<u8> before = encrypted.clone();
            test::check(!cipher.open(nonce, extra, encrypted, tag));
            test::check(encrypted == before);
            changed[i] ^= 1 << i % 8;
        }
    };
    refuses(tag);
    refuses(nonce);
    refuses(extra);
    refuses(encrypted);
    extra.push(0);
    test::check(!cipher.open(nonce, extra, encrypted, tag));
}

static test::Case known{"cipher: known results", [] {
    for (Engine engine : {Engine::best, Engine::portable}) {
        for (const Example& example : gcm)
            check(example.key.size() == 32 ? CipherKind::aes_128_gcm : CipherKind::aes_256_gcm,
                  example, engine);
        check(CipherKind::chacha20_poly1305, chacha20, engine);
    }
}};

static test::Case engines{"cipher: the same with and without instructions", [] {
    u8 state = 1;
    auto fill = [&](Span<u8> data) {  // from a hash, so that every bit occurs
        for (usize at = 0; at < data.size(); at += 32) {
            auto digest = crypto::hash(crypto::HashKind::sha256, {&state, 1});
            for (usize i = at; i < core::min(at + 32, data.size()); i++)
                data[i] = digest.bytes()[i - at] ^ static_cast<u8>(at >> 5);
            state++;
        }
    };
    for (CipherKind kind : {CipherKind::aes_128_gcm, CipherKind::aes_256_gcm}) {
        for (usize size = 0; size < 600; size += size < 300 ? 1 : 37) {
            u8 key[32], nonce[12], tag[16], other_tag[16];
            fill(key);
            fill(nonce);
            const Span<const u8> used(key, crypto::key_size(kind));
            const crypto::Cipher fast(kind, used), portable(kind, used, Engine::portable);
            Vec<u8> data = Vec<u8>::filled(size, 0), extra = Vec<u8>::filled(size * 7 % 311, 0);
            fill(data);
            fill(extra);
            Vec<u8> a = data.clone(), b = data.clone();
            fast.seal(nonce, extra, a, tag);
            portable.seal(nonce, extra, b, other_tag);
            test::check(a == b);
            test::check(crypto::is_same_secret(tag, other_tag));
            test::check(fast.open(nonce, extra, b, tag));
            test::check(b == data);
            tag[size % 16] ^= 1 << size % 8;
            test::check(!fast.open(nonce, extra, a, tag));
        }
    }
}};

static test::Case sizes{"cipher: all sizes", [] {
    Vec<u8> key = Vec<u8>::filled(32, 7), nonce = Vec<u8>::filled(12, 9);
    for (CipherKind kind :
         {CipherKind::aes_128_gcm, CipherKind::aes_256_gcm, CipherKind::chacha20_poly1305}) {
        crypto::Cipher cipher(kind, key.slice(0, crypto::key_size(kind)));
        Vec<u8> all = Vec<u8>::filled(200, 0);
        u8 tag[16];
        cipher.seal(nonce, {}, all, tag);
        for (usize size = 0; size < 200; size++) {
            Vec<u8> data = Vec<u8>::filled(size, 0);
            cipher.seal(nonce, {}, data, tag);
            test::check(crypto::is_same_secret(data, all.slice(0, size)));
            test::check(cipher.open(nonce, {}, data, tag));
            test::check(data == Vec<u8>::filled(size, 0));
        }
    }
    test::panics([&] { crypto::Cipher(CipherKind::aes_128_gcm, key); }, "the key has the wrong size");
    test::panics([&] {
        u8 tag[16];
        crypto::Cipher(CipherKind::aes_256_gcm, key).seal(key, {}, {}, tag);
    }, "wrong size");
}};

// There is no memory behind these sizes, so that the test crashes if they are not checked first.
static test::Case limits{"cipher: too much data", [] {
    const u8 key[32] = {}, nonce[12] = {};
    u8 tag[16] = {};
    struct Limit {
        CipherKind kind;
        usize data;
    };
    for (auto [kind, most] : {Limit{CipherKind::aes_128_gcm, 68'719'476'704},
                              Limit{CipherKind::aes_256_gcm, 68'719'476'704},
                              Limit{CipherKind::chacha20_poly1305, 274'877'906'880}}) {
        crypto::Cipher cipher(kind, {key, crypto::key_size(kind)});
        test::equal(crypto::max_data_size(kind), most);
        const Span<u8> data(static_cast<u8*>(nullptr), most + 1);
        test::check(!cipher.open(nonce, {}, data, tag));
        test::panics([&] { cipher.seal(nonce, {}, data, tag); }, "too long");
        const Span<const u8> extra(static_cast<const u8*>(nullptr), usize(1) << 61);
        test::check(!cipher.open(nonce, extra, {}, tag));
        test::panics([&] { cipher.seal(nonce, extra, {}, tag); }, "too long");
    }
}};
