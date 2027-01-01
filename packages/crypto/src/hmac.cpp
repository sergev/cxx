module crypto;

import core;

namespace crypto {

Hmac::Hmac(HashKind kind, Span<const u8> key) : inner_(kind), outer_(kind) {
    usize block = kind == HashKind::sha256 ? 64 : 128;
    Secret<128> padded;
    Span<u8> bytes = padded.resize(block);
    if (key.size() > block)
        copy_bytes(bytes.data(), hash(kind, key).bytes().data(), digest_size(kind));
    else
        copy_bytes(bytes.data(), key.data(), key.size());
    for (u8& b : bytes)
        b ^= 0x36;
    inner_.add(bytes);
    for (u8& b : bytes)
        b ^= 0x36 ^ 0x5c;
    outer_.add(bytes);
}

Digest Hmac::finish() const {
    Hasher outer = outer_;
    return outer.add(inner_.finish().bytes()).finish();
}

Digest hkdf_extract(HashKind kind, Span<const u8> salt, Span<const u8> secret) {
    return Hmac(kind, salt).add(secret).finish();  // no salt is the same as zeros
}

void hkdf_expand(HashKind kind, Span<const u8> key, Span<const u8> info, Span<u8> output) {
    core::check(output.size() <= 255 * digest_size(kind), "the output of HKDF is too long");
    Hmac start(kind, key);
    Digest previous;
    for (u8 i = 1; !output.is_empty(); i++) {
        Hmac next = start;
        previous = next.add(previous.bytes()).add(info).add({&i, 1}).finish();
        usize count = core::min(previous.size(), output.size());
        copy_bytes(output.data(), previous.bytes().data(), count);
        output = output.slice_from(count);
    }
}

void tls12_expand(HashKind kind, Span<const u8> secret, Str label, Span<const u8> seed1,
                  Span<const u8> seed2, Span<u8> output) {
    Hmac start(kind, secret);
    auto with_seed = [&](Hmac hmac) { return hmac.add(label).add(seed1).add(seed2).finish(); };
    Digest a = with_seed(start);
    while (!output.is_empty()) {
        Hmac next = start;
        next.add(a.bytes());
        Digest part = with_seed(next);
        usize count = core::min(part.size(), output.size());
        copy_bytes(output.data(), part.bytes().data(), count);
        output = output.slice_from(count);
        a = Hmac(start).add(a.bytes()).finish();
    }
}

}  // namespace crypto
