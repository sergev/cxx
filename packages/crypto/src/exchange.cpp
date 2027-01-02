// X25519 is after ec_c25519_m64.c of BearSSL.
module crypto;

import core;
import sys;

namespace {

// A number modulo 2^255 - 19. It is less than 2^255 + 400, so it may still be too large by once the
// modulus.
struct Residue {
    u64 e[4];
};

constexpr u64 low63 = ~u64(0) >> 1;

// Returns the lowest 64 bits of z and removes them.
u64 split(u128& z) {
    u64 low = static_cast<u64>(z);
    z >>= 64;
    return low;
}

// The number t + 2^255 * high, where `high` is small. 2^255 is the same as 19.
Residue fold(const u64* t, u64 high) {
    Residue result;
    u128 z = u128(t[0]) + 19 * high;
    for (int i = 0; i < 3; i++) {
        result.e[i] = split(z);
        z += t[i + 1];
    }
    result.e[3] = static_cast<u64>(z);
    return result;
}

Residue operator+(const Residue& a, const Residue& b) {
    u64 t[4];
    u128 z = 0;
    for (int i = 0; i < 4; i++) {
        z += u128(a.e[i]) + b.e[i];
        t[i] = split(z);
    }
    u64 high = static_cast<u64>(z) << 1 | t[3] >> 63;
    t[3] &= low63;
    return fold(t, high);
}

Residue operator-(const Residue& a, const Residue& b) {
    // Add 2^256 - 38, twice the modulus, so that the result is not negative.
    constexpr u64 twice[4] = {~u64(0) - 37, ~u64(0), ~u64(0), ~u64(0)};
    u64 t[4];
    i128 z = 0;
    for (int i = 0; i < 4; i++) {
        z += i128(a.e[i]) + twice[i] - b.e[i];
        t[i] = static_cast<u64>(z);
        z >>= 64;  // -1, 0 or 1
    }
    u64 high = static_cast<u64>(z) << 1 | t[3] >> 63;
    t[3] &= low63;
    return fold(t, high);
}

Residue operator*(const Residue& a, const Residue& b) {
    u64 t[8] = {};
    for (int i = 0; i < 4; i++) {
        u128 z = 0;
        for (int k = 0; k < 4; k++) {
            z += u128(a.e[i]) * b.e[k] + t[i + k];
            t[i + k] = split(z);
        }
        t[i + 4] = static_cast<u64>(z);
    }
    // t = low + 2^255 * middle + 2^510 * top, where top is 0 or 1.
    u64 middle[4], top = t[7] >> 62;
    for (int i = 0; i < 4; i++)
        middle[i] = t[i + 4] << 1 | t[i + 3] >> 63;
    middle[3] &= low63;
    t[3] &= low63;
    u128 z = 361 * top;
    for (int i = 0; i < 4; i++) {
        z += u128(middle[i]) * 19 + t[i];
        t[i] = split(z);
    }
    u64 high = static_cast<u64>(z) << 1 | t[3] >> 63;
    t[3] &= low63;
    return fold(t, high);
}

void swap_if(u32 condition, Residue& a, Residue& b) {
    u64 mask = -u64(hide(condition));
    for (int i = 0; i < 4; i++) {
        u64 change = mask & (a.e[i] ^ b.e[i]);
        a.e[i] ^= change;
        b.e[i] ^= change;
    }
}

}  // namespace

// result = scalar * point, where both are 32 bytes.
static void x25519(const u8* scalar, const u8* point, u8* result) {
    u8 k[32];
    copy_bytes(k, scalar, 32);
    k[0] &= 0xf8;
    k[31] = (k[31] & 0x7f) | 0x40;
    Residue x1;
    for (int i = 0; i < 4; i++)
        x1.e[i] = load_le64(point + 8 * i);
    x1.e[3] &= low63;

    // The names are those of RFC 7748, section 5.
    Residue x2{{1}}, z2{}, x3 = x1, z3{{1}};
    u32 swapped = 0;
    for (int i = 254; i >= 0; i--) {
        u32 bit = k[i / 8] >> i % 8 & 1;
        swap_if(swapped ^ bit, x2, x3);
        swap_if(swapped ^ bit, z2, z3);
        swapped = bit;
        const Residue a = x2 + z2, aa = a * a, b = x2 - z2, bb = b * b, e = aa - bb;
        const Residue da = (x3 - z3) * a, cb = (x3 + z3) * b;
        const Residue sum = da + cb, difference = da - cb;
        x3 = sum * sum;
        z3 = x1 * (difference * difference);
        x2 = aa * bb;
        z2 = e * (aa + e * Residue{{121665}});
    }
    swap_if(swapped, x2, x3);
    swap_if(swapped, z2, z3);

    // 1 / z2 = z2^(2^255 - 21). The exponent has 250 ones, and then 01011.
    Residue inverse = z2;
    for (int i = 253; i >= 0; i--) {
        inverse = inverse * inverse;
        if (i != 4 && i != 2)
            inverse = inverse * z2;
    }
    Residue x = x2 * inverse;
    // Subtract the modulus if it is not less: then adding 19 reaches 2^255.
    Residue reduced = fold(x.e, 1);
    u64 is_large = -(reduced.e[3] >> 63);
    reduced.e[3] &= low63;
    for (int i = 0; i < 4; i++)
        store_le64(result + 8 * i, x.e[i] ^ (is_large & (x.e[i] ^ reduced.e[i])));
    crypto::erase(k);
}

namespace crypto {

static usize secret_size(Group group) {
    switch (group) {
    case Group::x25519:
    case Group::p256: return 32;
    case Group::p384: return 48;
    case Group::x25519_mlkem768: return mlkem::seed_size + 32;
    }
    return 0;
}

static const Curve& curve_of(Group group) { return group == Group::p256 ? curve_p256 : curve_p384; }

core::Option<KeyPair> KeyPair::from_secret(Group group, Span<const u8> secret) {
    KeyPair result;
    result.group_ = group;
    if (secret.size() != secret_size(group))
        return core::none;
    result.secret_.assign(secret);
    const u8 generator[32] = {9};
    if (group == Group::x25519) {
        result.public_size_ = 32;
        x25519(secret.data(), generator, result.public_key_);
        return result;
    }
    if (group == Group::x25519_mlkem768) {
        result.public_size_ = mlkem::public_size + 32;
        mlkem::make_public_key(secret.data(), result.public_key_);
        x25519(secret.data() + mlkem::seed_size, generator,
               result.public_key_ + mlkem::public_size);
        return result;
    }
    const Curve& curve = curve_of(group);
    u32 order[curve_elements], number[curve_elements];
    decode(order, curve.order_bytes());
    bool is_good = decode_below(number, secret, order) && !is_zero(number);
    erase(number, sizeof number);
    if (!is_good)
        return core::none;
    result.public_size_ = curve.point_size();
    copy_bytes(result.public_key_, curve.generator, result.public_size_);
    multiply_point(curve, {result.public_key_, result.public_size_}, secret);
    return result;
}

KeyPair KeyPair::create(Group group) {
    Secret<96> secret;
    Span<u8> bytes = secret.resize(secret_size(group));
    for (;;) {
        sys::random_bytes(bytes);
        if (auto result = from_secret(group, bytes))  // nearly always
            return *result;
    }
}

// Some points make the result 0, whatever the secret is. Then this returns false.
static bool agree_x25519(const u8* secret, const u8* public_key, u8* result) {
    x25519(secret, public_key, result);
    const u8 zeros[32] = {};
    return !is_same_secret({result, 32}, zeros);
}

core::Option<KeyPair::Shared> KeyPair::agree(Span<const u8> public_key) const {
    Shared result;
    const u8* const secret = secret_.bytes().data();
    if (group_ == Group::x25519_mlkem768) {
        if (public_key.size() != mlkem::answer_size + 32)
            return core::none;
        u8* const both = result.resize(mlkem::shared_size + 32).data();
        mlkem::decrypt(secret, public_key_, public_key.data(), both);
        if (!agree_x25519(secret + mlkem::seed_size, public_key.data() + mlkem::answer_size,
                          both + mlkem::shared_size))
            return core::none;
        return result;
    }
    if (public_key.size() != public_size_)
        return core::none;
    if (group_ == Group::x25519) {
        if (!agree_x25519(secret, public_key.data(), result.resize(32).data()))
            return core::none;
        return result;
    }
    const Curve& curve = curve_of(group_);
    u8 point[largest_point];
    Span<u8> bytes(point, public_size_);
    copy_bytes(point, public_key.data(), public_size_);
    if (!multiply_point(curve, bytes, secret_.bytes()))
        return core::none;
    result.assign(bytes.slice(1, 1 + curve.size));
    erase(bytes);
    return result;
}

core::Option<KeyAnswer> KeyAnswer::create(Group group, Span<const u8> public_key) {
    KeyAnswer result;
    if (group == Group::x25519_mlkem768) {
        if (public_key.size() != mlkem::public_size + 32)
            return core::none;
        const auto own = KeyPair::create(Group::x25519);
        const auto second = own.agree(public_key.slice_from(mlkem::public_size));
        Secret<32> random;
        sys::random_bytes(random.resize(32));
        u8* const both = result.shared_.resize(mlkem::shared_size + 32).data();
        if (!second ||
            !mlkem::encrypt(public_key.data(), random.bytes().data(), result.public_key_, both))
            return core::none;
        copy_bytes(both + mlkem::shared_size, second->bytes().data(), 32);
        copy_bytes(result.public_key_ + mlkem::answer_size, own.public_key().data(), 32);
        result.public_size_ = mlkem::answer_size + 32;
        return result;
    }
    const auto own = KeyPair::create(group);
    const auto shared = own.agree(public_key);
    if (!shared)
        return core::none;
    result.shared_ = *shared;
    result.public_size_ = own.public_key().size();
    copy_bytes(result.public_key_, own.public_key().data(), result.public_size_);
    return result;
}

}  // namespace crypto
