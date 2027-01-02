// After the description in FIPS 203, with its names. Numbers modulo q are always less than q.
//
// Nothing that is secret decides about a jump or an index. Divisions are multiplications, because
// the time of a real one can depend on the numbers; that was a mistake in many programs
// (https://kyberslash.cr.yp.to).
module crypto;

import core;

static constexpr u32 q = 3329;
static constexpr int k = 3;

namespace {

// 256 numbers: a polynomial, or what the transformation makes of it.
struct Poly {
    u16 c[256];
    ~Poly() { crypto::erase(c, sizeof c); }
};
struct Vector {
    Poly p[k];
};

}  // namespace

// x, or x - q if it is not less than q. For x < 2 * q.
static constexpr u16 reduce_once(u32 x) {
    x -= q;
    return static_cast<u16>(x + (q & -(x >> 31)));
}
static constexpr u16 add(u32 a, u32 b) { return reduce_once(a + b); }
static constexpr u16 subtract(u32 a, u32 b) { return reduce_once(a + q - b); }

// x / q for x < 2^24, or one less.
static constexpr u32 divide(u32 x) { return static_cast<u32>(u64(x) * 5039 >> 24); }
static constexpr u16 multiply(u32 a, u32 b) {
    const u32 x = a * b;
    return reduce_once(x - divide(x) * q);
}

// Powers of 17, which is a 256th root of 1.
static constexpr u32 reverse_bits(u32 i) {
    u32 result = 0;
    for (int bit = 0; bit < 7; bit++)
        result |= (i >> bit & 1) << (6 - bit);
    return result;
}
static constexpr u16 power_of_17(u32 exponent) {
    u16 result = 1;
    for (u32 i = 0; i < exponent; i++)
        result = multiply(result, 17);
    return result;
}

namespace {

struct Powers {
    u16 zeta[128];   // 17^reverse(i)
    u16 gamma[128];  // 17^(2 * reverse(i) + 1)
    constexpr Powers() {
        for (u32 i = 0; i < 128; i++) {
            zeta[i] = power_of_17(reverse_bits(i));
            gamma[i] = multiply(multiply(zeta[i], zeta[i]), 17);
        }
    }
};

}  // namespace

static constexpr Powers powers;
static_assert(powers.zeta[1] == 1729 && powers.gamma[127] == 1175);

// Algorithm 9
static void transform(Poly& f) {
    int i = 1;
    for (int size = 128; size >= 2; size /= 2)
        for (int start = 0; start < 256; start += 2 * size) {
            const u16 zeta = powers.zeta[i++];
            for (int j = start; j < start + size; j++) {
                const u16 t = multiply(zeta, f.c[j + size]);
                f.c[j + size] = subtract(f.c[j], t);
                f.c[j] = add(f.c[j], t);
            }
        }
}

// Algorithm 10
static void transform_back(Poly& f) {
    int i = 127;
    for (int size = 2; size <= 128; size *= 2)
        for (int start = 0; start < 256; start += 2 * size) {
            const u16 zeta = powers.zeta[i--];
            for (int j = start; j < start + size; j++) {
                const u16 t = f.c[j];
                f.c[j] = add(t, f.c[j + size]);
                f.c[j + size] = multiply(zeta, subtract(f.c[j + size], t));
            }
        }
    for (u16& c : f.c)
        c = multiply(c, 3303);  // 1 / 128
}

static void add_to(Poly& sum, const Poly& f) {
    for (int i = 0; i < 256; i++)
        sum.c[i] = add(sum.c[i], f.c[i]);
}

// sum += f * g, where all are transformed (algorithms 11 and 12).
static void add_product(Poly& sum, const Poly& f, const Poly& g) {
    for (int i = 0; i < 128; i++) {
        const u32 a0 = f.c[2 * i], a1 = f.c[2 * i + 1], b0 = g.c[2 * i], b1 = g.c[2 * i + 1];
        const u32 low = add(multiply(a0, b0), multiply(multiply(a1, b1), powers.gamma[i]));
        const u32 high = add(multiply(a0, b1), multiply(a1, b0));
        sum.c[2 * i] = add(sum.c[2 * i], low);
        sum.c[2 * i + 1] = add(sum.c[2 * i + 1], high);
    }
}

static void add_product(Poly& sum, const Vector& f, const Vector& g) {
    for (int i = 0; i < k; i++)
        add_product(sum, f.p[i], g.p[i]);
}

// An element of the matrix A, from public random numbers (algorithm 7).
static void make_element(Poly& f, const u8* rho, int row, int column) {
    Sponge stream(Sponge::Kind::shake128);
    const u8 place[2] = {static_cast<u8>(column), static_cast<u8>(row)};
    stream.add({rho, 32}).add(place);
    for (int i = 0; i < 256;) {
        u8 b[3];
        stream.take(b);
        const u32 first = b[0] | (b[1] & 15u) << 8, second = b[1] >> 4 | u32(b[2]) << 4;
        if (first < q)
            f.c[i++] = static_cast<u16>(first);
        if (second < q && i < 256)
            f.c[i++] = static_cast<u16>(second);
    }
}

// Small random numbers, from -2 to 2 (algorithm 8).
static void make_small(Poly& f, const u8* seed, u8 number) {
    u8 bytes[128];
    Sponge(Sponge::Kind::shake256).add({seed, 32}).add({&number, 1}).take(bytes);
    for (int i = 0; i < 256; i++) {
        const u32 bits = bytes[i / 2] >> 4 * (i % 2);
        f.c[i] = subtract((bits & 1) + (bits >> 1 & 1), (bits >> 2 & 1) + (bits >> 3 & 1));
    }
    crypto::erase(bytes);
}
static void make_small(Vector& v, const u8* seed, u8 number) {
    for (int i = 0; i < k; i++)
        make_small(v.p[i], seed, static_cast<u8>(number + i));
}

// Writes numbers with so many bits each (algorithm 5). `bits` is public.
static void encode(u8* out, const Poly& f, int bits) {
    u32 rest = 0;
    int size = 0;
    for (u16 c : f.c) {
        rest |= u32(c) << size;
        for (size += bits; size >= 8; size -= 8, rest >>= 8)
            *out++ = static_cast<u8>(rest);
    }
}
static void decode(Poly& f, const u8* in, int bits) {
    u32 rest = 0;
    int size = 0;
    for (u16& c : f.c) {
        for (; size < bits; size += 8)
            rest |= u32(*in++) << size;
        c = static_cast<u16>(rest & ((1u << bits) - 1));
        rest >>= bits;
        size -= bits;
    }
}

// Rounds x * 2^bits / q.
static void compress(Poly& f, int bits) {
    for (u16& c : f.c) {
        const u32 x = u32(c) << bits;
        u32 result = divide(x);
        const u32 rest = x - result * q;  // less than 2 * q
        result += (q / 2 - rest) >> 31;
        result += (q + q / 2 - rest) >> 31;
        c = static_cast<u16>(result & ((1u << bits) - 1));
    }
}
static void decompress(Poly& f, int bits) {
    for (u16& c : f.c)
        c = static_cast<u16>((c * q + (1u << (bits - 1))) >> bits);
}

static constexpr usize poly_size = 384;  // with 12 bits for each number
static constexpr usize u_size = 320;     // with 10 bits
static constexpr usize v_size = 128;     // with 4 bits

// SHA3-512, which gives two values of 32 bytes.
static void hash_to_two(u8* result, Span<const u8> a, Span<const u8> b) {
    Sponge(Sponge::Kind::sha3_512).add(a).add(b).take({result, 64});
}

// The secret vector, transformed. `seeds` gets the seeds for A and for the small numbers.
static void make_secret(Vector& s, u8* seeds, const u8* d) {
    const u8 number = k;
    hash_to_two(seeds, {d, 32}, {&number, 1});
    make_small(s, seeds + 32, 0);
    for (Poly& p : s.p)
        transform(p);
}

// Algorithm 14
static void encrypt_message(u8* out, const u8* public_key, const u8* message, const u8* seed) {
    const u8* rho = public_key + k * poly_size;
    Vector t, y;
    for (int i = 0; i < k; i++)
        decode(t.p[i], public_key + i * poly_size, 12);
    make_small(y, seed, 0);
    for (Poly& p : y.p)
        transform(p);
    for (int i = 0; i < k; i++) {
        Poly u{}, element, error;
        for (int j = 0; j < k; j++) {
            make_element(element, rho, j, i);
            add_product(u, element, y.p[j]);
        }
        transform_back(u);
        make_small(error, seed, static_cast<u8>(k + i));
        add_to(u, error);
        compress(u, 10);
        encode(out + i * u_size, u, 10);
    }
    Poly v{}, error, m;
    add_product(v, t, y);
    transform_back(v);
    make_small(error, seed, 2 * k);
    add_to(v, error);
    decode(m, message, 1);
    decompress(m, 1);
    add_to(v, m);
    compress(v, 4);
    encode(out + k * u_size, v, 4);
}

// Algorithm 13
void mlkem::make_public_key(const u8* seed, u8* public_key) {
    crypto::Secret<64> seeds;
    u8* const rho = seeds.resize(64).data();
    Vector s, e;
    make_secret(s, rho, seed);
    make_small(e, rho + 32, k);
    for (int i = 0; i < k; i++) {
        Poly t{}, element;
        for (int j = 0; j < k; j++) {
            make_element(element, rho, i, j);
            add_product(t, element, s.p[j]);
        }
        transform(e.p[i]);
        add_to(t, e.p[i]);
        encode(public_key + i * poly_size, t, 12);
    }
    copy_bytes(public_key + k * poly_size, rho, 32);
}

// Algorithms 15 and 18
void mlkem::decrypt(const u8* seed, const u8* public_key, const u8* answer, u8* shared) {
    crypto::Secret<64> seeds, results;
    crypto::Secret<32> message;
    u8* const m = message.resize(32).data();
    {
        Vector s, u;
        Poly v, product{};
        make_secret(s, seeds.resize(64).data(), seed);
        for (int i = 0; i < k; i++) {
            decode(u.p[i], answer + i * u_size, 10);
            decompress(u.p[i], 10);
            transform(u.p[i]);
        }
        decode(v, answer + k * u_size, 4);
        decompress(v, 4);
        add_product(product, s, u);
        transform_back(product);
        for (int i = 0; i < 256; i++)
            v.c[i] = subtract(v.c[i], product.c[i]);
        compress(v, 1);
        encode(m, v, 1);
    }

    // Encrypt it again. The result is the same only if the other side has followed the rules.
    u8 key_hash[32];
    Sponge(Sponge::Kind::sha3_256).add({public_key, public_size}).take(key_hash);
    u8* const good = results.resize(64).data();
    hash_to_two(good, {m, 32}, key_hash);
    u8 again[answer_size];
    encrypt_message(again, public_key, m, good + 32);
    u32 difference = 0;
    for (usize i = 0; i < answer_size; i++)
        difference |= again[i] ^ answer[i];
    crypto::erase(again);

    crypto::Secret<32> other;
    u8* const bad = other.resize(32).data();
    Sponge(Sponge::Kind::shake256).add({seed + 32, 32}).add({answer, answer_size}).take({bad, 32});
    const u32 is_bad = is_different(difference, 0);
    for (usize i = 0; i < shared_size; i++)
        shared[i] = static_cast<u8>(select(is_bad, bad[i], good[i]));
}

// Algorithms 17 and 20
bool mlkem::encrypt(const u8* public_key, const u8* random, u8* answer, u8* shared) {
    // All numbers must be less than q (section 7.2). Each 3 bytes have two of them.
    for (usize i = 0; i < k * poly_size; i += 3) {
        const u8* b = public_key + i;
        if ((b[0] | (b[1] & 15u) << 8) >= q || (b[1] >> 4 | u32(b[2]) << 4) >= q)
            return false;
    }
    u8 key_hash[32];
    Sponge(Sponge::Kind::sha3_256).add({public_key, public_size}).take(key_hash);
    crypto::Secret<64> results;
    u8* const both = results.resize(64).data();
    hash_to_two(both, {random, 32}, key_hash);
    encrypt_message(answer, public_key, random, both + 32);
    copy_bytes(shared, both, shared_size);
    return true;
}
