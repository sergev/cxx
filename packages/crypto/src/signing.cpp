// After ecdsa_i31_sign_raw.c and hmac_drbg.c of BearSSL.
module crypto;

import core;

namespace {

// Random numbers that are made from a secret (RFC 6979, section 3.2).
class SecretNumbers {
public:
    SecretNumbers(crypto::HashKind kind, Span<const u8> seed1, Span<const u8> seed2) : kind_(kind) {
        u8 start[crypto::max_digest_size];
        const usize size = crypto::digest_size(kind);
        __builtin_memset(start, 0, size);
        key_ = crypto::Digest({start, size});
        __builtin_memset(start, 1, size);
        value_ = crypto::Digest({start, size});
        for (u8 step : {u8(0), u8(1)}) {
            key_ = crypto::Hmac(kind, key_.bytes())
                       .add(value_.bytes()).add({&step, 1}).add(seed1).add(seed2).finish();
            value_ = crypto::Hmac(kind, key_.bytes()).add(value_.bytes()).finish();
        }
    }
    void take(Span<u8> result) {
        while (!result.is_empty()) {
            value_ = crypto::Hmac(kind_, key_.bytes()).add(value_.bytes()).finish();
            const usize size = core::min(result.size(), value_.size());
            copy_bytes(result.data(), value_.bytes().data(), size);
            result = result.slice_from(size);
        }
        const u8 zero = 0;
        key_ = crypto::Hmac(kind_, key_.bytes()).add(value_.bytes()).add({&zero, 1}).finish();
        value_ = crypto::Hmac(kind_, key_.bytes()).add(value_.bytes()).finish();
    }

private:
    crypto::HashKind kind_;
    crypto::Digest key_, value_;
};

// Numbers that are overwritten at the end.
struct Numbers {
    u32 x[curve_elements], k[curve_elements], m[curve_elements];
    u32 t1[curve_elements], t2[curve_elements], t3[curve_elements];
    u8 bytes[48];
    u8 point[largest_point];
    ~Numbers() { crypto::erase(this, sizeof *this); }
};

}  // namespace

// Appends a number in DER. The signature is public, so its size may depend on it.
static usize append_number(u8* out, Span<const u8> number) {
    while (number.size() > 1 && number[0] == 0)
        number = number.slice_from(1);
    const usize zero = number[0] >= 0x80 ? 1 : 0;  // otherwise it would be negative
    out[0] = 2;
    out[1] = static_cast<u8>(number.size() + zero);
    out[2] = 0;
    copy_bytes(out + 2 + zero, number.data(), number.size());
    return 2 + zero + number.size();
}

namespace crypto {

core::Option<SigningKey> SigningKey::from_secret(Group group, Span<const u8> secret) {
    if (group != Group::p256 && group != Group::p384)
        return core::none;
    auto pair = KeyPair::from_secret(group, secret);
    if (!pair)
        return core::none;
    return SigningKey(*pair, secret);
}

Signature SigningKey::sign(HashKind kind, const Digest& digest) const {
    core::check(digest.size() == digest_size(kind), "the hash has another size than its kind");
    const Curve& curve = group() == Group::p256 ? curve_p256 : curve_p384;
    const usize size = curve.size;
    u32 n[curve_elements];
    decode(n, curve.order_bytes());
    const u32 n0 = montgomery_factor(n);

    Numbers v{};
    decode_below(v.x, secret_.bytes(), n);  // `from_secret` has checked it

    // The highest bits of the hash, as many as n has. It is less than 2 * n.
    const usize used = core::min(digest.size(), size);
    copy_bytes(v.bytes + size - used, digest.bytes().data(), used);
    decode(v.m, {v.bytes, size});
    v.m[0] = n[0];
    subtract_if(not_(subtract_if(0, v.m, n)), v.m, n);
    encode({v.bytes, size}, v.m);

    // k, from 1 to n - 1. Nearly always the first one is good, and the others say nothing about it.
    SecretNumbers numbers(kind, secret_.bytes(), {v.bytes, size});
    do
        numbers.take({v.bytes, size});
    while (!decode_below(v.k, {v.bytes, size}, n) || is_zero(v.k));

    // r is x of the point k * G. It is less than 2 * n. Neither r nor s can be 0 in practice: nobody
    // knows a message for it.
    u32 r[curve_elements] = {};
    copy_bytes(v.point, curve.generator, curve.point_size());
    multiply_point(curve, {v.point, curve.point_size()}, {v.bytes, size});
    decode(r, {v.point + 1, size});
    r[0] = n[0];
    subtract_if(not_(subtract_if(0, r, n)), r, n);

    // s = (m + x * r) / k. With k / R^2 the inverse is R^2 / k, and then each product can lose an R.
    from_montgomery(v.k, n, n0);
    from_montgomery(v.k, n, n0);
    invert(v.k, n, n0, v.t1, v.t2);
    from_montgomery(v.m, n, n0);
    montgomery_multiply(v.t1, v.x, r, n, n0);
    const u32 carry = add_if(1, v.t1, v.m);
    subtract_if(carry | not_(subtract_if(0, v.t1, n)), v.t1, n);
    montgomery_multiply(v.t3, v.t1, v.k, n, n0);

    Signature result;
    u8* const out = result.bytes_;
    encode({v.bytes, size}, r);
    usize end = 2 + append_number(out + 2, {v.bytes, size});
    encode({v.bytes, size}, v.t3);
    end += append_number(out + end, {v.bytes, size});
    out[0] = 0x30;
    out[1] = static_cast<u8>(end - 2);
    result.size_ = end;
    return result;
}

}  // namespace crypto
