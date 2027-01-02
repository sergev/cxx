// AES, GHASH and SHA-256 with instructions of the processor. Their time does not depend on the
// data.
//
// The first part has the few operations that differ between processors. For ARM they are written in
// assembly, because Clang changes the names of its own functions for them.
module crypto;

import core;

// 16 bytes, seen in different ways. The lowest byte comes first.
typedef u8 Bytes __attribute__((vector_size(16)));
typedef u32 Words __attribute__((vector_size(16)));
typedef u64 Halves __attribute__((vector_size(16)));

#if defined(__aarch64__)

#define WITH_AES __attribute__((target("aes")))
#define WITH_SHA __attribute__((target("sha2")))
#define INLINE static inline __attribute__((always_inline))

// Bit 0 is for AES and GCM, bit 1 for SHA-256.
static u8 find_instructions() {
#if defined(__ARM_FEATURE_AES) && defined(__ARM_FEATURE_SHA2)
    return 3;  // every processor for this system has them
#else
    // Linux answers this instead of the processor.
    u64 features;
    asm("mrs %0, id_aa64isar0_el1" : "=r"(features));
    return static_cast<u8>(((features >> 4 & 15) >= 2) | ((features >> 12 & 15) >= 1) << 1);
#endif
}

INLINE WITH_AES void encrypt_blocks(Bytes* blocks, const Bytes* keys, u32 rounds) {
    for (u32 round = 0; round + 1 < rounds; round++)
        for (int i = 0; i < 8; i++)
            asm("aese %0.16b, %1.16b\n\taesmc %0.16b, %0.16b" : "+w"(blocks[i]) : "w"(keys[round]));
    for (int i = 0; i < 8; i++) {
        asm("aese %0.16b, %1.16b" : "+w"(blocks[i]) : "w"(keys[rounds - 1]));
        blocks[i] ^= keys[rounds];
    }
}

// The product of two polynomials: the lower halves of a and b, or the upper ones.
INLINE WITH_AES Halves multiply_low(Halves a, Halves b) {
    Halves result;
    asm("pmull %0.1q, %1.1d, %2.1d" : "=w"(result) : "w"(a), "w"(b));
    return result;
}
INLINE WITH_AES Halves multiply_high(Halves a, Halves b) {
    Halves result;
    asm("pmull2 %0.1q, %1.2d, %2.2d" : "=w"(result) : "w"(a), "w"(b));
    return result;
}

// The order of a to h in two vectors, as the instructions want it, and back.
#define PACK_LOW 0, 1, 2, 3
#define PACK_HIGH 4, 5, 6, 7
#define UNPACK_LOW 0, 1, 2, 3
#define UNPACK_HIGH 4, 5, 6, 7

// Four rounds of SHA-256.
INLINE WITH_SHA void do_rounds(Words& abcd, Words& efgh, Words input) {
    Words before = abcd;
    asm("sha256h %q0, %q1, %2.4s" : "+w"(abcd) : "w"(efgh), "w"(input));
    asm("sha256h2 %q0, %q1, %2.4s" : "+w"(efgh) : "w"(before), "w"(input));
}

// The next four numbers, after the last 16.
INLINE WITH_SHA Words next_words(Words w0, Words w1, Words w2, Words w3) {
    asm("sha256su0 %0.4s, %1.4s" : "+w"(w0) : "w"(w1));
    asm("sha256su1 %0.4s, %1.4s, %2.4s" : "+w"(w0) : "w"(w2), "w"(w3));
    return w0;
}

#elif defined(__x86_64__)

#define WITH_AES __attribute__((target("aes,pclmul,ssse3")))
#define WITH_SHA __attribute__((target("sha,ssse3,sse4.1")))
#define INLINE static inline __attribute__((always_inline))

typedef long long SignedHalves __attribute__((vector_size(16)));
typedef int SignedWords __attribute__((vector_size(16)));

static u8 find_instructions() {
    u32 most, a, b, c, d;
    auto ask = [&](u32 leaf) {
        asm("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(leaf), "c"(0));
    };
    ask(0);
    most = a;
    ask(1);
    const bool has_ssse3 = c >> 9 & 1, has_sse41 = c >> 19 & 1;
    const bool has_aes = has_ssse3 && (c >> 1 & 1) && (c >> 25 & 1);
    bool has_sha = false;
    if (most >= 7) {
        ask(7);
        has_sha = has_ssse3 && has_sse41 && (b >> 29 & 1);
    }
    return static_cast<u8>(has_aes | has_sha << 1);
}

INLINE WITH_AES void encrypt_blocks(Bytes* blocks, const Bytes* keys, u32 rounds) {
    for (int i = 0; i < 8; i++)
        blocks[i] ^= keys[0];
    for (u32 round = 1; round < rounds; round++)
        for (int i = 0; i < 8; i++)
            blocks[i] = (Bytes)__builtin_ia32_aesenc128((SignedHalves)blocks[i],
                                                        (SignedHalves)keys[round]);
    for (int i = 0; i < 8; i++)
        blocks[i] = (Bytes)__builtin_ia32_aesenclast128((SignedHalves)blocks[i],
                                                        (SignedHalves)keys[rounds]);
}

// The product of two polynomials: the lower halves of a and b, or the upper ones.
INLINE WITH_AES Halves multiply_low(Halves a, Halves b) {
    return (Halves)__builtin_ia32_pclmulqdq128((SignedHalves)a, (SignedHalves)b, 0x00);
}
INLINE WITH_AES Halves multiply_high(Halves a, Halves b) {
    return (Halves)__builtin_ia32_pclmulqdq128((SignedHalves)a, (SignedHalves)b, 0x11);
}

// The order of a to h in two vectors, as the instructions want it, and back.
#define PACK_LOW 5, 4, 1, 0
#define PACK_HIGH 7, 6, 3, 2
#define UNPACK_LOW 3, 2, 7, 6
#define UNPACK_HIGH 1, 0, 5, 4

// Four rounds of SHA-256.
INLINE WITH_SHA void do_rounds(Words& abef, Words& cdgh, Words input) {
    cdgh = (Words)__builtin_ia32_sha256rnds2((SignedWords)cdgh, (SignedWords)abef,
                                             (SignedWords)input);
    input = __builtin_shufflevector(input, input, 2, 3, 2, 3);
    abef = (Words)__builtin_ia32_sha256rnds2((SignedWords)abef, (SignedWords)cdgh,
                                             (SignedWords)input);
}

// The next four numbers, after the last 16.
INLINE WITH_SHA Words next_words(Words w0, Words w1, Words w2, Words w3) {
    Words sum = (Words)__builtin_ia32_sha256msg1((SignedWords)w0, (SignedWords)w1) +
                __builtin_shufflevector(w2, w3, 1, 2, 3, 4);
    return (Words)__builtin_ia32_sha256msg2((SignedWords)sum, (SignedWords)w3);
}

#endif

// What the processor has, plus 128. Asking can be slow in a virtual machine, so do it only once. If
// two threads do it at the same time, they get the same answer.
static u8 instructions() {
    static u8 known = 0;
    u8 result = __atomic_load_n(&known, __ATOMIC_RELAXED);
    if (result == 0) {
        result = find_instructions() | 128;
        __atomic_store_n(&known, result, __ATOMIC_RELAXED);
    }
    return result;
}

namespace crypto {

bool has_aes_instructions() { return instructions() & 1; }
bool has_sha256_instructions() { return instructions() & 2; }

}  // namespace crypto

// AES

INLINE Bytes load(const u8* from) {
    Bytes result;
    __builtin_memcpy(&result, from, 16);
    return result;
}

WITH_AES void fast_aes_stream(const AesKeys& keys, u32 rounds, const u8* nonce, u32 counter,
                              Span<u8> data) {
    Bytes round_keys[15];
    for (u32 i = 0; i <= rounds; i++)
        round_keys[i] = load(keys.rounds[i]);
    Words start = {load_le32(nonce), load_le32(nonce + 4), load_le32(nonce + 8), 0};
    u8* at = data.data();
    usize rest = data.size();
    while (rest > 0) {
        Bytes blocks[8];
        for (int i = 0; i < 8; i++) {
            start[3] = __builtin_bswap32(counter++);
            blocks[i] = (Bytes)start;
        }
        encrypt_blocks(blocks, round_keys, rounds);
        if (rest < sizeof blocks) {
            u8 stream[sizeof blocks];
            __builtin_memcpy(stream, blocks, sizeof blocks);
            for (usize i = 0; i < rest; i++)
                at[i] ^= stream[i];
            crypto::erase(stream, sizeof stream);
            break;
        }
        for (int i = 0; i < 8; i++) {
            Bytes sum = load(at + 16 * i) ^ blocks[i];
            __builtin_memcpy(at + 16 * i, &sum, 16);
        }
        at += sizeof blocks, rest -= sizeof blocks;
    }
    crypto::erase(round_keys, sizeof round_keys);
}

// GHASH. The instructions see the bits of a polynomial in the opposite order to GCM. RFC 8452,
// appendix A, shows that one can turn around the bytes instead, if the key is multiplied by x. The
// polynomial is then x^128 + x^127 + x^126 + x^121 + 1, and each product is divided by x^128.

INLINE WITH_AES Halves load_reversed(const u8* from) {
    Bytes b = load(from);
    return (Halves)__builtin_shufflevector(b, b, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1,
                                           0);
}

INLINE Halves exchange(Halves a) { return __builtin_shufflevector(a, a, 1, 0); }

namespace {

// A sum of products of 256 bits. The middle part belongs to the upper half of the lower part, and
// to the lower half of the upper part.
struct Product {
    Halves low = {}, middle = {}, high = {};
};

}  // namespace

INLINE WITH_AES void add_product(Product& sum, Halves a, Halves b) {
    Halves other = exchange(b);
    sum.low ^= multiply_low(a, b);
    sum.high ^= multiply_high(a, b);
    sum.middle ^= multiply_low(a, other) ^ multiply_high(a, other);
}

// Adds multiples of the polynomial until the lower 128 bits are zero, and returns the others.
INLINE WITH_AES Halves reduce(const Product& sum) {
    const Halves zero = {}, polynomial = {0xc200000000000000, 0xc200000000000000};
    Halves low = sum.low ^ __builtin_shufflevector(zero, sum.middle, 0, 2);
    Halves high = sum.high ^ __builtin_shufflevector(sum.middle, zero, 1, 2);
    for (int i = 0; i < 2; i++)
        low = exchange(low) ^ multiply_low(low, polynomial);
    return high ^ low;
}

WITH_AES void prepare_ghash(AesKeys& keys, const u8* hash_key) {
    u64 high = load_be64(hash_key), low = load_be64(hash_key + 8);
    const u64 carry = -u64(hide(static_cast<u32>(high >> 63)));  // all bits, or none
    high = (high << 1 | low >> 63) ^ (carry & 0xc200000000000000);
    low = low << 1 ^ (carry & 1);
    const Halves key = {low, high};
    Halves power = key;
    for (int i = 0; i < 8; i++) {
        __builtin_memcpy(keys.powers[i], &power, 16);
        Product next;
        add_product(next, power, key);
        power = reduce(next);
    }
}

WITH_AES void fast_ghash(u8* sum, const AesKeys& keys, Span<const u8> data) {
    Halves y = load_reversed(sum);
    const u8* at = data.data();
    usize rest = data.size();
    while (rest > 0) {
        u8 last[16] = {};
        if (rest < 16) {
            copy_bytes(last, at, rest);
            at = last, rest = 16;
        }
        // The first block of a group is multiplied by the highest power.
        const usize count = core::min(rest / 16, 8);
        Product product;
        for (usize i = 0; i < count; i++) {
            Halves block = load_reversed(at + 16 * i);
            const auto power = (Halves)load(keys.powers[count - 1 - i]);
            add_product(product, i == 0 ? block ^ y : block, power);
        }
        y = reduce(product);
        at += 16 * count, rest -= 16 * count;
    }
    const u64 low = y[0], high = y[1];
    store_be64(sum, high);
    store_be64(sum + 8, low);
}

// SHA-256

WITH_SHA void fast_add_blocks_256(u32* state, const u32* constants, const u8* blocks,
                                  usize count) {
    auto first = (Words)load(reinterpret_cast<const u8*>(state));
    auto second = (Words)load(reinterpret_cast<const u8*>(state + 4));
    Words a = __builtin_shufflevector(first, second, PACK_LOW);
    Words b = __builtin_shufflevector(first, second, PACK_HIGH);
    for (; count > 0; count--, blocks += 64) {
        const Words a_before = a, b_before = b;
        Words w[4];
        for (int i = 0; i < 4; i++) {
            Bytes x = load(blocks + 16 * i);
            w[i] = (Words)__builtin_shufflevector(x, x, 3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15,
                                                  14, 13, 12);
        }
        for (int i = 0; i < 64; i += 4) {
            do_rounds(a, b, w[0] + (Words)load(reinterpret_cast<const u8*>(constants + i)));
            Words next = i < 48 ? next_words(w[0], w[1], w[2], w[3]) : w[0];
            w[0] = w[1], w[1] = w[2], w[2] = w[3], w[3] = next;
        }
        a += a_before, b += b_before;
    }
    first = __builtin_shufflevector(a, b, UNPACK_LOW);
    second = __builtin_shufflevector(a, b, UNPACK_HIGH);
    __builtin_memcpy(state, &first, 16);
    __builtin_memcpy(state + 4, &second, 16);
}
