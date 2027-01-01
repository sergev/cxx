import core;
import sha256;
import test;
import text;

using core::Str, core::usize;

static test::Case known{"known checksums", [] {
    test::equal(sha256::hex_of(""), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    test::equal(sha256::hex_of("abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    test::equal(sha256::hex_of("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
                "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    text::String million;
    for (int i = 0; i < 1000000; i++)
        million.push('a');
    test::equal(sha256::hex_of(million), "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}};

static test::Case pieces{"data in pieces", [] {
    text::String data;
    for (int i = 0; i < 300; i++)
        data.push(static_cast<char>(i * 7 % 128));
    for (usize size = 0; size <= 300; size++) {
        auto whole = sha256::of(data.slice(0, size));
        for (usize step : {1, 13, 64, 65}) {
            sha256::Hasher hasher;
            for (usize at = 0; at < size; at += step)
                hasher.add(data.slice(at, core::min(at + step, size)));
            test::check(hasher.finish() == whole);
            test::check(hasher.finish() == whole);  // asking does not change it
        }
    }
}};
