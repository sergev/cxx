// After crc32.c and adler32.c of zlib. The CRC takes 4 bytes at a time, with tables that the
// compiler makes, or 8 if the processor has an instruction for it.
module zlib;

import core;

namespace zlib {

static constexpr u32 polynomial = 0xedb88320;  // p(x) reflected, x^32 implied

struct CrcTables {
    u32 t[4][256];
};

static constexpr CrcTables make_crc_tables() {
    CrcTables c{};
    for (u32 n = 0; n < 256; n++) {
        u32 p = n;
        for (int k = 0; k < 8; k++)
            p = p & 1 ? (p >> 1) ^ polynomial : p >> 1;
        c.t[0][n] = p;
    }
    for (u32 n = 0; n < 256; n++)
        for (int k = 1; k < 4; k++)
            c.t[k][n] = (c.t[k - 1][n] >> 8) ^ c.t[0][c.t[k - 1][n] & 0xff];
    return c;
}

static constexpr CrcTables crc_tables = make_crc_tables();

// a(x) * b(x) mod p(x), reflected; a must not be zero.
static constexpr u32 multmodp(u32 a, u32 b) {
    u32 m = u32(1) << 31;
    u32 p = 0;
    for (;;) {
        if (a & m) {
            p ^= b;
            if ((a & (m - 1)) == 0)
                break;
        }
        m >>= 1;
        b = b & 1 ? (b >> 1) ^ polynomial : b >> 1;
    }
    return p;
}

struct X2n {
    u32 t[32];
};

static constexpr X2n make_x2n() {
    X2n x{};
    u32 p = u32(1) << 30;  // x^1
    x.t[0] = p;
    for (int n = 1; n < 32; n++)
        x.t[n] = p = multmodp(p, p);
    return x;
}

static constexpr X2n x2n = make_x2n();

// x^(n * 2^k) mod p(x).
static constexpr u32 x2nmodp(u64 n, u32 k) {
    u32 p = u32(1) << 31;  // x^0
    while (n) {
        if (n & 1)
            p = multmodp(x2n.t[k & 31], p);
        n >>= 1;
        k++;
    }
    return p;
}

static constexpr u32 base = 65521;      // largest prime below 65536
static constexpr u32 most_sums = 5552;  // most bytes before a sum can pass 2^32

#ifdef __ARM_FEATURE_CRC32

static u32 add_word(u32 crc, const u8* p) {
    u64 word;
    __builtin_memcpy(&word, p, 8);
    return __builtin_arm_crc32d(crc, word);
}

// Takes 8 bytes at a time, and leaves less than that. Each step has to wait for the one before, so
// large data are done in three parts at the same time.
static u32 add_words(const u8*& p, usize& n, u32 crc) {
    constexpr usize part = 8192;
    constexpr u32 one_part = x2nmodp(part, 3), two_parts = x2nmodp(2 * part, 3);
    for (; n >= 3 * part; p += 3 * part, n -= 3 * part) {
        u32 second = 0, third = 0;
        for (usize i = 0; i < part; i += 8) {
            crc = add_word(crc, p + i);
            second = add_word(second, p + part + i);
            third = add_word(third, p + 2 * part + i);
        }
        // A zero stays zero.
        crc = (crc ? multmodp(crc, two_parts) : 0) ^
              (second ? multmodp(second, one_part) : 0) ^ third;
    }
    for (; n >= 8; p += 8, n -= 8)
        crc = add_word(crc, p);
    return crc;
}

#else

static u32 add_words(const u8*&, usize&, u32 crc) {
    return crc;
}

#endif

u32 crc32(Span<const u8> data, u32 crc) {
    const u8* p = data.data();
    usize n = data.size();

    crc = add_words(p, n, ~crc);
    while (n && (reinterpret_cast<usize>(p) & 3)) {
        crc = (crc >> 8) ^ crc_tables.t[0][(crc ^ *p++) & 0xff];
        n--;
    }
    while (n >= 4) {
        u32 w;
        __builtin_memcpy(&w, p, 4);
        crc ^= w;
        crc = crc_tables.t[3][crc & 0xff] ^ crc_tables.t[2][(crc >> 8) & 0xff] ^
              crc_tables.t[1][(crc >> 16) & 0xff] ^ crc_tables.t[0][crc >> 24];
        p += 4;
        n -= 4;
    }
    while (n--)
        crc = (crc >> 8) ^ crc_tables.t[0][(crc ^ *p++) & 0xff];
    return ~crc;
}

u32 adler32(Span<const u8> data, u32 adler) {
    const u8* p = data.data();
    usize len = data.size();
    u32 sum2 = (adler >> 16) & 0xffff;
    adler &= 0xffff;

    if (len == 1) {
        adler += p[0];
        if (adler >= base)
            adler -= base;
        sum2 += adler;
        if (sum2 >= base)
            sum2 -= base;
        return adler | (sum2 << 16);
    }

    if (len < 16) {
        while (len--) {
            adler += *p++;
            sum2 += adler;
        }
        if (adler >= base)
            adler -= base;
        sum2 %= base;
        return adler | (sum2 << 16);
    }

    while (len >= most_sums) {
        len -= most_sums;
        for (u32 n = most_sums; n; n--) {
            adler += *p++;
            sum2 += adler;
        }
        adler %= base;
        sum2 %= base;
    }
    if (len) {
        while (len--) {
            adler += *p++;
            sum2 += adler;
        }
        adler %= base;
        sum2 %= base;
    }
    return adler | (sum2 << 16);
}

u32 combine_crc32(u32 a, u32 b, u64 size_of_b) { return multmodp(x2nmodp(size_of_b, 3), a) ^ b; }

u32 combine_adler32(u32 adler_a, u32 adler_b, u64 len_b) {
    u32 rem = u32(len_b % base);
    u32 sum1 = adler_a & 0xffff;
    u32 sum2 = u32((u64(rem) * sum1) % base);
    sum1 += (adler_b & 0xffff) + base - 1;
    sum2 += ((adler_a >> 16) & 0xffff) + ((adler_b >> 16) & 0xffff) + base - rem;
    if (sum1 >= base)
        sum1 -= base;
    if (sum1 >= base)
        sum1 -= base;
    if (sum2 >= (base << 1))
        sum2 -= (base << 1);
    if (sum2 >= base)
        sum2 -= base;
    return sum1 | (sum2 << 16);
}

}  // namespace zlib
