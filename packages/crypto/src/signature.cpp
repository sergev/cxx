// After rsa_i31_pub.c, rsa_pss_sig_unpad.c and ecdsa_i31_vrfy_raw.c of BearSSL.
module crypto;

import core;

namespace crypto {

static constexpr usize largest_modulus = 8192 / 8;
static constexpr usize rsa_elements = 8192 / 31 + 3;

static Span<const u8> without_zeros(Span<const u8> number) {
    while (!number.is_empty() && number[0] == 0)
        number = number.slice_from(1);
    return number;
}

// Undoes the calculation of the signer. The result is as long as the modulus.
static Span<const u8> open_rsa(const RsaKey& key, Span<const u8> signature, u8* space) {
    const Span<const u8> modulus = without_zeros(key.modulus), exponent = without_zeros(key.exponent);
    const usize size = modulus.size();
    if (size < 2048 / 8 || size > largest_modulus || (size == 2048 / 8 && modulus[0] < 0x80) ||
        signature.size() != size)
        return {};
    if (exponent.is_empty() || exponent.size() > 8 || !(exponent[exponent.size() - 1] & 1) ||
        (exponent.size() == 1 && exponent[0] == 1))
        return {};
    u32 m[rsa_elements], x[rsa_elements], t1[rsa_elements], t2[rsa_elements];
    decode(m, modulus);
    const u32 m0 = montgomery_factor(m);
    if (m0 == 0 || !decode_below(x, signature, m))
        return {};
    public_power(x, exponent, m, m0, t1, t2);
    encode({space, size}, x);
    return {space, size};
}

bool verify_rsa_pkcs1(const RsaKey& key, HashKind kind, const Digest& digest,
                      Span<const u8> signature) {
    if (digest.size() != digest_size(kind))
        return false;
    u8 space[largest_modulus], expected[largest_modulus];
    const auto message = open_rsa(key, signature, space);
    if (message.is_empty())
        return false;
    // Make what must be there and compare everything. Reading it would be risky: if anything is
    // skipped, signatures can be forged.
    const u8 last = kind == HashKind::sha256 ? 1 : kind == HashKind::sha384 ? 2 : 3;
    const u8 size = static_cast<u8>(digest.size());
    const u8 prefix[] = {0x30, static_cast<u8>(17 + size), 0x30, 13, 6, 9, 0x60, 0x86, 0x48, 1,
                         0x65, 3, 4, 2, last, 5, 0, 4, size};
    const usize total = message.size(), start = total - size - sizeof prefix;
    __builtin_memset(expected, 0xff, total);
    expected[0] = 0;
    expected[1] = 1;
    expected[start - 1] = 0;
    copy_bytes(expected + start, prefix, sizeof prefix);
    copy_bytes(expected + total - size, digest.bytes().data(), size);
    return message == Span<const u8>(expected, total);
}

bool verify_rsa_pss(const RsaKey& key, HashKind kind, const Digest& digest,
                    Span<const u8> signature) {
    const usize hash_size = digest_size(kind);
    if (digest.size() != hash_size)
        return false;
    u8 space[largest_modulus];
    const auto opened = open_rsa(key, signature, space);
    if (opened.is_empty())
        return false;
    // The message has one bit less than the modulus: zeros, a 1, the salt, a hash and 0xbc. Everything
    // before the hash is hidden by other bits, which are made from the hash.
    const u8 top = without_zeros(key.modulus)[0];
    const int top_bits = 31 - __builtin_clz(top);  // in the first byte
    Span<u8> message(space, opened.size());
    if (top_bits == 0) {
        if (message[0] != 0)
            return false;
        message = message.slice_from(1);
    } else if (message[0] >> top_bits != 0) {
        return false;
    }
    if (message[message.size() - 1] != 0xbc)
        return false;
    const usize hidden_size = message.size() - hash_size - 1;
    const Span<u8> hidden = message.slice(0, hidden_size);
    const Span<const u8> found = message.slice(hidden_size, hidden_size + hash_size);
    for (usize at = 0, i = 0; at < hidden_size; i++) {
        u8 counter[4];
        store_be32(counter, static_cast<u32>(i));
        const Digest bits = Hasher(kind).add(found).add(counter).finish();
        for (usize k = 0; k < hash_size && at < hidden_size; k++, at++)
            hidden[at] ^= bits.bytes()[k];
    }
    if (top_bits != 0)
        hidden[0] &= static_cast<u8>((1 << top_bits) - 1);
    const usize zeros = hidden_size - hash_size - 1;
    for (usize i = 0; i < zeros; i++)
        if (hidden[i] != 0)
            return false;
    if (hidden[zeros] != 1)
        return false;
    const u8 padding[8] = {};
    return Hasher(kind).add(padding).add(digest.bytes()).add(hidden.slice_from(zeros + 1)).finish() ==
           Digest(found);
}

// Removes a number in DER from the start of the data. Nothing if it is negative or not in the
// shortest form.
static core::Option<Span<const u8>> take_number(Span<const u8>& data) {
    if (data.size() < 3 || data[0] != 2 || data[1] == 0 || data[1] > 127 || data.size() - 2 < data[1])
        return core::none;
    const auto number = data.slice(2, 2 + data[1]);
    data = data.slice_from(2 + data[1]);
    if (number[0] >= 0x80 || (number[0] == 0 && number.size() > 1 && number[1] < 0x80))
        return core::none;
    return number;
}

bool verify_ecdsa(Group group, Span<const u8> key, const Digest& digest, Span<const u8> signature) {
    if ((group != Group::p256 && group != Group::p384) || digest.size() == 0)
        return false;
    const Curve& curve = group == Group::p256 ? curve_p256 : curve_p384;
    if (key.size() != curve.point_size())
        return false;

    // At most 2 * (2 + 49) bytes, so the size has one byte.
    if (signature.size() < 2 || signature[0] != 0x30 || signature[1] > 127 ||
        signature[1] != signature.size() - 2)
        return false;
    auto rest = signature.slice_from(2);
    const auto r_bytes = take_number(rest);
    if (!r_bytes)
        return false;
    const auto s_bytes = take_number(rest);
    if (!s_bytes || !rest.is_empty())
        return false;

    u32 n[curve_elements], r[curve_elements], s[curve_elements];
    u32 t1[curve_elements], t2[curve_elements];
    decode(n, curve.order_bytes());
    const u32 n0 = montgomery_factor(n);
    if (!decode_below(r, *r_bytes, n) || !decode_below(s, *s_bytes, n) || is_zero(r) || is_zero(s))
        return false;
    // The inverse gets the Montgomery form, because 1 / (s / R) = (1 / s) * R.
    from_montgomery(s, n, n0);
    invert(s, n, n0, t1, t2);

    // The highest bits of the hash, as many as n has. The sizes of both are whole bytes. It is less
    // than 2 * n.
    u8 number[48] = {};
    const usize used = core::min(digest.size(), curve.size);
    copy_bytes(number + curve.size - used, digest.bytes().data(), used);
    u32 e[curve_elements] = {};
    decode(e, {number, curve.size});
    e[0] = n[0];
    subtract_if(not_(subtract_if(0, e, n)), e, n);

    u8 u1[48], u2[48], point[largest_point];
    montgomery_multiply(t1, e, s, n, n0);
    encode({u1, curve.size}, t1);
    montgomery_multiply(t1, r, s, n, n0);
    encode({u2, curve.size}, t1);
    copy_bytes(point, key.data(), key.size());
    if (!multiply_points(curve, {point, curve.point_size()}, {u2, curve.size}, {u1, curve.size}))
        return false;

    // Compare x modulo n with r. x is less than 2 * n.
    u32 x[curve_elements] = {};
    decode(x, {point + 1, curve.size});
    x[0] = n[0];
    subtract_if(not_(subtract_if(0, x, n)), x, n);
    subtract_if(1, x, r);
    return is_zero(x);
}

}  // namespace crypto
