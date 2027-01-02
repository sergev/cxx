// After chacha20_ct.c, poly1305_ctmulq.c, aes_ct64*.c, ghash_ctmul64.c and gcm.c of BearSSL. Nothing
// here uses a table, because the time for reading it can depend on the secret. AES and GHASH are in
// engine.cpp too, for processors that have instructions for them.
module crypto;

import core;

// ChaCha20

static constexpr u32 rotate_left(u32 value, int count) {
    return value << count | value >> (32 - count);
}

static void chacha20(const u8* key, const u8* nonce, u32 counter, Span<u8> data) {
    u32 start[16] = {0x61707865, 0x3320646e, 0x79622d32, 0x6b206574};
    for (int i = 0; i < 8; i++)
        start[4 + i] = load_le32(key + 4 * i);
    for (int i = 0; i < 3; i++)
        start[13 + i] = load_le32(nonce + 4 * i);
    u8* at = data.data();
    usize rest = data.size();
    while (rest > 0) {
        start[12] = counter++;
        u32 s[16];
        copy_bytes(s, start, sizeof s);
        auto mix = [&](int a, int b, int c, int d) {
            s[a] += s[b], s[d] = rotate_left(s[d] ^ s[a], 16);
            s[c] += s[d], s[b] = rotate_left(s[b] ^ s[c], 12);
            s[a] += s[b], s[d] = rotate_left(s[d] ^ s[a], 8);
            s[c] += s[d], s[b] = rotate_left(s[b] ^ s[c], 7);
        };
        for (int i = 0; i < 10; i++) {
            mix(0, 4, 8, 12), mix(1, 5, 9, 13), mix(2, 6, 10, 14), mix(3, 7, 11, 15);
            mix(0, 5, 10, 15), mix(1, 6, 11, 12), mix(2, 7, 8, 13), mix(3, 4, 9, 14);
        }
        u8 stream[64];
        for (int i = 0; i < 16; i++)
            store_le32(stream + 4 * i, s[i] + start[i]);
        usize count = core::min(rest, 64);
        for (usize i = 0; i < count; i++)
            at[i] ^= stream[i];
        at += count, rest -= count;
    }
}

// Poly1305: calculates modulo 2^130 - 5, with numbers of three parts of 44 bits. The parts of the key
// are shifted left by 20 bits, so that the upper half of a product is what belongs to the next part.

namespace {

class Poly1305 {
public:
    explicit Poly1305(const u8* key) {
        u64 low = load_le64(key) & 0x0ffffffc0fffffff, high = load_le64(key + 8) & 0x0ffffffc0ffffffc;
        r0_ = low << 20;
        r1_ = (low >> 24 | high << 40) & ~u64(0xfffff);
        r2_ = high >> 4 & ~u64(0xfffff);
        u64 u1 = 20 * (r1_ >> 20);
        t1_ = u1 << 20;
        u2_ = 20 * r2_;
        t2_ = (u2_ + (u1 >> 24)) & ~u64(0xfffff);
    }

    // Adds zeros up to a multiple of 16 bytes.
    void add(Span<const u8> data) {
        const u8* at = data.data();
        usize rest = data.size();
        for (; rest >= 16; at += 16, rest -= 16)
            add_block(at);
        if (rest > 0) {
            u8 last[16] = {};
            copy_bytes(last, at, rest);
            add_block(last);
        }
    }

    // `pad` is the second half of the key.
    void finish(const u8* pad, u8* tag) {
        for (int i = 0; i < 2; i++) {
            a1_ += a0_ >> 44, a0_ &= mask;
            a2_ += a1_ >> 44, a1_ &= mask;
            a0_ += 5 * (a2_ >> 42), a2_ &= mask >> 2;
        }
        u32 v0 = static_cast<u32>(a0_);
        u32 v1 = static_cast<u32>(a0_ >> 32) | static_cast<u32>(a1_) << 12;
        u32 v2 = static_cast<u32>(a1_ >> 20) | static_cast<u32>(a2_) << 24;
        u32 v3 = static_cast<u32>(a2_ >> 8);
        u32 v4 = static_cast<u32>(a2_ >> 40);
        // The result may still be one of the 5 numbers that are not less than the modulus.
        u32 too_large = is_greater(v0, 0xfffffffa) & is_equal(v1, 0xffffffff) &
                        is_equal(v2, 0xffffffff) & is_equal(v3, 0xffffffff) & is_equal(v4, 3);
        u64 sum = u64(select(too_large, v0 + 5, v0)) + load_le32(pad);
        store_le32(tag, static_cast<u32>(sum));
        sum = (sum >> 32) + select(too_large, 0, v1) + load_le32(pad + 4);
        store_le32(tag + 4, static_cast<u32>(sum));
        sum = (sum >> 32) + select(too_large, 0, v2) + load_le32(pad + 8);
        store_le32(tag + 8, static_cast<u32>(sum));
        sum = (sum >> 32) + select(too_large, 0, v3) + load_le32(pad + 12);
        store_le32(tag + 12, static_cast<u32>(sum));
    }

private:
    static constexpr u64 mask = (u64(1) << 44) - 1;

    void add_block(const u8* block) {
        u64 low = load_le64(block), high = load_le64(block + 8);
        a0_ += low & mask;
        a1_ += (low >> 44 | high << 20) & mask;
        a2_ += (high >> 24) + (u64(1) << 40);
        u64 c[3], d[3];
        auto multiply = [&](int i, u64 m0, u64 m1, u64 m2) {
            u128 p0 = u128(a0_) * m0, p1 = u128(a1_) * m1, p2 = u128(a2_) * m2;
            d[i] = static_cast<u64>(p0 >> 64) + static_cast<u64>(p1 >> 64) +
                   static_cast<u64>(p2 >> 64);
            c[i] = (static_cast<u64>(p0) >> 20) + (static_cast<u64>(p1) >> 20) +
                   (static_cast<u64>(p2) >> 20);
        };
        multiply(0, r0_, u2_, t1_);
        multiply(1, r1_, r0_, t2_);
        multiply(2, r2_, r1_, r0_);
        a0_ = c[0] + 20 * d[2];
        a1_ = c[1] + d[0];
        a2_ = c[2] + d[1];
        a1_ += a0_ >> 44, a0_ &= mask;
        a2_ += a1_ >> 44, a1_ &= mask;
        a0_ += 20 * (a2_ >> 44), a2_ &= mask;
    }

    u64 r0_, r1_, r2_, t1_, t2_, u2_;
    u64 a0_ = 0, a1_ = 0, a2_ = 0;
};

}  // namespace

// AES, for 4 blocks at the same time. Each of the 8 numbers has one bit of every byte, so that the
// table of AES becomes a circuit of logical operations.

// The circuit of Boyar and Peralta, "A new combinational logic minimization technique with
// applications to cryptology" (https://eprint.iacr.org/2009/191.pdf).
static void substitute(u64* q) {
    u64 x0 = q[7], x1 = q[6], x2 = q[5], x3 = q[4], x4 = q[3], x5 = q[2], x6 = q[1], x7 = q[0];
    // Top linear transformation.
    u64 y14 = x3 ^ x5, y13 = x0 ^ x6, y9 = x0 ^ x3, y8 = x0 ^ x5, t0 = x1 ^ x2, y1 = t0 ^ x7;
    u64 y4 = y1 ^ x3, y12 = y13 ^ y14, y2 = y1 ^ x0, y5 = y1 ^ x6, y3 = y5 ^ y8, t1 = x4 ^ y12;
    u64 y15 = t1 ^ x5, y20 = t1 ^ x1, y6 = y15 ^ x7, y10 = y15 ^ t0, y11 = y20 ^ y9, y7 = x7 ^ y11;
    u64 y17 = y10 ^ y11, y19 = y10 ^ y8, y16 = t0 ^ y11, y21 = y13 ^ y16, y18 = x0 ^ y16;
    // Non-linear section.
    u64 t2 = y12 & y15, t3 = y3 & y6, t4 = t3 ^ t2, t5 = y4 & x7, t6 = t5 ^ t2, t7 = y13 & y16;
    u64 t8 = y5 & y1, t9 = t8 ^ t7, t10 = y2 & y7, t11 = t10 ^ t7, t12 = y9 & y11, t13 = y14 & y17;
    u64 t14 = t13 ^ t12, t15 = y8 & y10, t16 = t15 ^ t12, t17 = t4 ^ t14, t18 = t6 ^ t16;
    u64 t19 = t9 ^ t14, t20 = t11 ^ t16, t21 = t17 ^ y20, t22 = t18 ^ y19, t23 = t19 ^ y21;
    u64 t24 = t20 ^ y18, t25 = t21 ^ t22, t26 = t21 & t23, t27 = t24 ^ t26, t28 = t25 & t27;
    u64 t29 = t28 ^ t22, t30 = t23 ^ t24, t31 = t22 ^ t26, t32 = t31 & t30, t33 = t32 ^ t24;
    u64 t34 = t23 ^ t33, t35 = t27 ^ t33, t36 = t24 & t35, t37 = t36 ^ t34, t38 = t27 ^ t36;
    u64 t39 = t29 & t38, t40 = t25 ^ t39, t41 = t40 ^ t37, t42 = t29 ^ t33, t43 = t29 ^ t40;
    u64 t44 = t33 ^ t37, t45 = t42 ^ t41, z0 = t44 & y15, z1 = t37 & y6, z2 = t33 & x7;
    u64 z3 = t43 & y16, z4 = t40 & y1, z5 = t29 & y7, z6 = t42 & y11, z7 = t45 & y17;
    u64 z8 = t41 & y10, z9 = t44 & y12, z10 = t37 & y3, z11 = t33 & y4, z12 = t43 & y13;
    u64 z13 = t40 & y5, z14 = t29 & y2, z15 = t42 & y9, z16 = t45 & y14, z17 = t41 & y8;
    // Bottom linear transformation.
    u64 t46 = z15 ^ z16, t47 = z10 ^ z11, t48 = z5 ^ z13, t49 = z9 ^ z10, t50 = z2 ^ z12;
    u64 t51 = z2 ^ z5, t52 = z7 ^ z8, t53 = z0 ^ z3, t54 = z6 ^ z7, t55 = z16 ^ z17;
    u64 t56 = z12 ^ t48, t57 = t50 ^ t53, t58 = z4 ^ t46, t59 = z3 ^ t54, t60 = t46 ^ t57;
    u64 t61 = z14 ^ t57, t62 = t52 ^ t58, t63 = t49 ^ t58, t64 = z4 ^ t59, t65 = t61 ^ t62;
    u64 t66 = z1 ^ t63, s0 = t59 ^ t63, s6 = t56 ^ ~t62, s7 = t48 ^ ~t60, t67 = t64 ^ t65;
    u64 s3 = t53 ^ t66, s4 = t51 ^ t66, s5 = t47 ^ t65, s1 = t64 ^ ~s3, s2 = t55 ^ ~t67;
    q[7] = s0;
    q[6] = s1;
    q[5] = s2;
    q[4] = s3;
    q[3] = s4;
    q[2] = s5;
    q[1] = s6;
    q[0] = s7;
}

// Exchanges rows and columns of the bits. Doing it twice changes nothing.
static void transpose(u64* q) {
    auto exchange = [](u64 low, int shift, u64& x, u64& y) {
        u64 a = x, b = y;
        x = (a & low) | (b & low) << shift;
        y = (a & ~low) >> shift | (b & ~low);
    };
    for (int i = 0; i < 8; i += 2)
        exchange(0x5555555555555555, 1, q[i], q[i + 1]);
    for (int i : {0, 1, 4, 5})
        exchange(0x3333333333333333, 2, q[i], q[i + 2]);
    for (int i = 0; i < 4; i++)
        exchange(0x0f0f0f0f0f0f0f0f, 4, q[i], q[i + 4]);
}

static void interleave(u64& q0, u64& q1, const u32* w) {
    u64 x[4];
    for (int i = 0; i < 4; i++) {
        x[i] = w[i];
        x[i] = (x[i] | x[i] << 16) & 0x0000ffff0000ffff;
        x[i] = (x[i] | x[i] << 8) & 0x00ff00ff00ff00ff;
    }
    q0 = x[0] | x[2] << 8;
    q1 = x[1] | x[3] << 8;
}

static void separate(u32* w, u64 q0, u64 q1) {
    const u64 parts[4] = {q0, q1, q0 >> 8, q1 >> 8};
    for (int i = 0; i < 4; i++) {
        u64 x = parts[i] & 0x00ff00ff00ff00ff;
        x = (x | x >> 8) & 0x0000ffff0000ffff;
        w[i] = static_cast<u32>(x) | static_cast<u32>(x >> 16);
    }
}

static u32 substitute_word(u32 word) {
    u64 q[8] = {word};
    transpose(q);
    substitute(q);
    transpose(q);
    return static_cast<u32>(q[0]);
}

// Writes 4 numbers for each round and the start. Returns the number of rounds.
static u32 expand_key(u32* w, Span<const u8> key) {
    static constexpr u8 constants[] = {0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80, 0x1b, 0x36};
    const u32 words = static_cast<u32>(key.size() / 4), rounds = words + 6;
    for (u32 i = 0; i < words; i++)
        w[i] = load_le32(key.data() + 4 * i);
    for (u32 i = words; i < 4 * (rounds + 1); i++) {
        u32 last = w[i - 1];
        if (i % words == 0)
            last = substitute_word(last << 24 | last >> 8) ^ constants[i / words - 1];
        else if (words > 6 && i % words == 4)
            last = substitute_word(last);
        w[i] = w[i - words] ^ last;
    }
    return rounds;
}

// Writes the same key for each of the 4 blocks: 8 numbers for each round and the start.
static void spread_keys(u64* round_keys, const u32* w, u32 rounds) {
    for (u32 round = 0; round <= rounds; round++) {
        u64* q = round_keys + 8 * round;
        interleave(q[0], q[4], w + 4 * round);
        q[1] = q[2] = q[3] = q[0];
        q[5] = q[6] = q[7] = q[4];
        transpose(q);
    }
}

static void shift_rows(u64* q) {
    for (int i = 0; i < 8; i++) {
        u64 x = q[i];
        q[i] = (x & 0x000000000000ffff) | (x & 0x00000000fff00000) >> 4 |
               (x & 0x00000000000f0000) << 12 | (x & 0x0000ff0000000000) >> 8 |
               (x & 0x000000ff00000000) << 8 | (x & 0xf000000000000000) >> 12 |
               (x & 0x0fff000000000000) << 4;
    }
}

static void mix_columns(u64* q) {
    u64 a[8], r[8];
    for (int i = 0; i < 8; i++) {
        a[i] = q[i];
        r[i] = a[i] >> 16 | a[i] << 48;
    }
    auto half = [&](int i) {
        u64 x = a[i] ^ r[i];
        return x << 32 | x >> 32;
    };
    const u64 top = a[7] ^ r[7];
    q[0] = top ^ r[0] ^ half(0);
    for (int i = 1; i < 8; i++)
        q[i] = a[i - 1] ^ r[i - 1] ^ (i == 1 || i == 3 || i == 4 ? top : 0) ^ r[i] ^ half(i);
}

static void encrypt_blocks(const u64* round_keys, u32 rounds, u64* q) {
    auto add_key = [&](u32 round) {
        for (int i = 0; i < 8; i++)
            q[i] ^= round_keys[8 * round + i];
    };
    add_key(0);
    for (u32 round = 1; round <= rounds; round++) {
        substitute(q);
        shift_rows(q);
        if (round < rounds)
            mix_columns(q);
        add_key(round);
    }
}

// Adds the encrypted numbers counter, counter + 1 and so on to the data.
static void aes_stream(const u64* round_keys, u32 rounds, const u8* nonce, u32 counter,
                       Span<u8> data) {
    u32 start[16];
    for (int i = 0; i < 16; i++)
        if (i % 4 != 3)
            start[i] = load_le32(nonce + 4 * (i % 4));
    u8* at = data.data();
    usize rest = data.size();
    while (rest > 0) {
        for (int i = 0; i < 4; i++)
            start[4 * i + 3] = __builtin_bswap32(counter++);
        u64 q[8];
        for (int i = 0; i < 4; i++)
            interleave(q[i], q[i + 4], start + 4 * i);
        transpose(q);
        encrypt_blocks(round_keys, rounds, q);
        transpose(q);
        u32 w[16];
        for (int i = 0; i < 4; i++)
            separate(w + 4 * i, q[i], q[i + 4]);
        u8 stream[64];
        for (int i = 0; i < 16; i++)
            store_le32(stream + 4 * i, w[i]);
        usize count = core::min(rest, 64);
        for (usize i = 0; i < count; i++)
            at[i] ^= stream[i];
        at += count, rest -= count;
    }
}

// GHASH: calculates with polynomials of 128 bits. An ordinary multiplication gives the product of two
// polynomials if the carries cannot reach the next bit that matters, so use every fourth bit.

static u64 multiply_polynomials(u64 x, u64 y) {
    constexpr u64 ones = 0x1111111111111111;
    u64 a[4], b[4], result = 0;
    for (int i = 0; i < 4; i++) {
        a[i] = x & ones << i;
        b[i] = y & ones << i;
    }
    for (int i = 0; i < 4; i++) {
        u64 z = 0;
        for (int k = 0; k < 4; k++)
            z ^= a[k] * b[(i - k) & 3];
        result |= z & ones << i;
    }
    return result;
}

static u64 reverse(u64 x) { return __builtin_bitreverse64(x); }

// Adds zeros up to a multiple of 16 bytes.
static void ghash(u8* sum, const u8* key, Span<const u8> data) {
    u64 y1 = load_be64(sum), y0 = load_be64(sum + 8);
    const u64 h1 = load_be64(key), h0 = load_be64(key + 8), h2 = h0 ^ h1;
    const u64 h0r = reverse(h0), h1r = reverse(h1), h2r = h0r ^ h1r;
    const u8* at = data.data();
    usize rest = data.size();
    while (rest > 0) {
        u8 block[16] = {};
        usize count = core::min(rest, 16);
        copy_bytes(block, at, count);
        at += count, rest -= count;
        y1 ^= load_be64(block);
        y0 ^= load_be64(block + 8);

        // The reversed numbers give the upper halves of the products.
        u64 y0r = reverse(y0), y1r = reverse(y1);
        u64 z0 = multiply_polynomials(y0, h0), z1 = multiply_polynomials(y1, h1);
        u64 z2 = multiply_polynomials(y0 ^ y1, h2) ^ z0 ^ z1;
        u64 z0h = multiply_polynomials(y0r, h0r), z1h = multiply_polynomials(y1r, h1r);
        u64 z2h = multiply_polynomials(y0r ^ y1r, h2r) ^ z0h ^ z1h;
        z0h = reverse(z0h) >> 1;
        z1h = reverse(z1h) >> 1;
        z2h = reverse(z2h) >> 1;

        u64 v0 = z0, v1 = z0h ^ z2, v2 = z1 ^ z2h, v3 = z1h;
        v3 = v3 << 1 | v2 >> 63;
        v2 = v2 << 1 | v1 >> 63;
        v1 = v1 << 1 | v0 >> 63;
        v0 = v0 << 1;
        v2 ^= v0 ^ v0 >> 1 ^ v0 >> 2 ^ v0 >> 7;
        v1 ^= v0 << 63 ^ v0 << 62 ^ v0 << 57;
        v3 ^= v1 ^ v1 >> 1 ^ v1 >> 2 ^ v1 >> 7;
        v2 ^= v1 << 63 ^ v1 << 62 ^ v1 << 57;
        y0 = v2;
        y1 = v3;
    }
    store_be64(sum, y1);
    store_be64(sum + 8, y0);
}

namespace crypto {

Cipher::Cipher(CipherKind kind, Span<const u8> key, Engine engine)
    : kind_(kind), is_fast_(kind != CipherKind::chacha20_poly1305 && engine == Engine::best &&
                            has_aes_instructions()) {
    core::check(key.size() == key_size(kind), "the key has the wrong size");
    if (kind == CipherKind::chacha20_poly1305) {
        copy_bytes(key_, key.data(), 32);
        return;
    }
    u32 words[60];
    rounds_ = expand_key(words, key);
    if (is_fast_)
        copy_bytes(fast_keys_.rounds, words, 16 * (rounds_ + 1));
    else
        spread_keys(round_keys_, words, rounds_);
    erase(words, sizeof words);
    const u8 zeros[12] = {};
    add_aes_stream(zeros, 0, hash_key_);
    if (is_fast_)
        prepare_ghash(fast_keys_, hash_key_);
}

void Cipher::add_aes_stream(const u8* nonce, u32 counter, Span<u8> data) const {
    if (is_fast_)
        fast_aes_stream(fast_keys_, rounds_, nonce, counter, data);
    else
        aes_stream(round_keys_, rounds_, nonce, counter, data);
}

void Cipher::add_to_ghash(u8* sum, Span<const u8> data) const {
    if (is_fast_)
        fast_ghash(sum, fast_keys_, data);
    else
        ghash(sum, hash_key_, data);
}

void Cipher::encrypt(const u8* nonce, Span<u8> data) const {
    if (kind_ == CipherKind::chacha20_poly1305)
        chacha20(key_, nonce, 1, data);
    else
        add_aes_stream(nonce, 2, data);
}

void Cipher::compute_tag(const u8* nonce, Span<const u8> extra, Span<const u8> data,
                         u8* tag) const {
    u8 sizes[16];
    if (kind_ == CipherKind::chacha20_poly1305) {
        Secret<32> key;  // for this nonce
        Span<u8> bytes = key.resize(32);
        chacha20(key_, nonce, 0, bytes);
        Poly1305 sum(bytes.data());
        sum.add(extra);
        sum.add(data);
        store_le64(sizes, extra.size());
        store_le64(sizes + 8, data.size());
        sum.add(sizes);
        sum.finish(bytes.data() + 16, tag);
        erase(&sum, sizeof sum);
    } else {
        __builtin_memset(tag, 0, tag_size);
        add_to_ghash(tag, extra);
        add_to_ghash(tag, data);
        store_be64(sizes, extra.size() * 8);
        store_be64(sizes + 8, data.size() * 8);
        add_to_ghash(tag, sizes);
        add_aes_stream(nonce, 1, {tag, tag_size});
    }
}

// GCM stores the sizes in bits, in 64 bits each. ChaCha20-Poly1305 stores them in bytes, so that
// `extra` can have any size; but nobody needs 2^61 bytes, and one rule is simpler.
static bool is_too_long(CipherKind kind, Span<const u8> extra, Span<const u8> data) {
    return data.size() > max_data_size(kind) || extra.size() >> 61 != 0;
}

void Cipher::seal(Span<const u8> nonce, Span<const u8> extra, Span<u8> data, Span<u8> tag) const {
    core::check(nonce.size() == nonce_size && tag.size() == tag_size,
                "the nonce or the tag has the wrong size");
    core::check(!is_too_long(kind_, extra, data), "the data are too long for one nonce");
    encrypt(nonce.data(), data);
    compute_tag(nonce.data(), extra, data, tag.data());
}

bool Cipher::open(Span<const u8> nonce, Span<const u8> extra, Span<u8> data,
                  Span<const u8> tag) const {
    core::check(nonce.size() == nonce_size && tag.size() == tag_size,
                "the nonce or the tag has the wrong size");
    if (is_too_long(kind_, extra, data))
        return false;
    u8 expected[tag_size];
    compute_tag(nonce.data(), extra, data, expected);
    bool is_good = is_same_secret(expected, tag);
    erase(expected);  // the right tag would help to forge these data
    if (is_good)
        encrypt(nonce.data(), data);
    return is_good;
}

}  // namespace crypto
