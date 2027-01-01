// Functions that the compiler calls by itself and that other systems have in their C
// library. See "Functions the compiler calls by itself" in docs/toolchain.md.
module sys;

import core;

using core::i128, core::i64, core::u128, core::u64, core::u8, core::usize, core::f32, core::f64;

// Keeps the compiler from replacing the loop in `memcpy` with a call of `memcpy`.
#define RUNTIME [[clang::no_builtin]]

// Eight bytes at any address.
typedef u64 __attribute__((aligned(1), may_alias)) Word;

extern "C" {

RUNTIME void* memcpy(void* to, const void* from, usize size) {
    u8* d = static_cast<u8*>(to);
    const u8* s = static_cast<const u8*>(from);
    for (; size >= 32; size -= 32, d += 32, s += 32)
        for (int i = 0; i < 4; i++)
            reinterpret_cast<Word*>(d)[i] = reinterpret_cast<const Word*>(s)[i];
    for (; size >= 8; size -= 8, d += 8, s += 8)
        *reinterpret_cast<Word*>(d) = *reinterpret_cast<const Word*>(s);
    while (size-- > 0)
        *d++ = *s++;
    return to;
}

RUNTIME void* memmove(void* to, const void* from, usize size) {
    u8* d = static_cast<u8*>(to);
    const u8* s = static_cast<const u8*>(from);
    if (reinterpret_cast<usize>(d) - reinterpret_cast<usize>(s) >= size) {
        // `to` is not inside the source, so the order from the start is safe.
        for (; size >= 8; size -= 8, d += 8, s += 8)
            *reinterpret_cast<Word*>(d) = *reinterpret_cast<const Word*>(s);
        while (size-- > 0)
            *d++ = *s++;
        return to;
    }
    while (size >= 8) {
        size -= 8;
        *reinterpret_cast<Word*>(d + size) = *reinterpret_cast<const Word*>(s + size);
    }
    while (size-- > 0)
        d[size] = s[size];
    return to;
}

RUNTIME void* memset(void* start, int value, usize size) {
    u8* d = static_cast<u8*>(start);
    u64 word = static_cast<u8>(value) * u64(0x0101010101010101);
    for (; size >= 8; size -= 8, d += 8)
        *reinterpret_cast<Word*>(d) = word;
    while (size-- > 0)
        *d++ = static_cast<u8>(value);
    return start;
}

RUNTIME int memcmp(const void* a, const void* b, usize size) {
    const u8* x = static_cast<const u8*>(a);
    const u8* y = static_cast<const u8*>(b);
    for (; size >= 8 && *reinterpret_cast<const Word*>(x) == *reinterpret_cast<const Word*>(y);
         size -= 8)
        x += 8, y += 8;
    for (; size > 0; size--, x++, y++)
        if (*x != *y)
            return *x - *y;
    return 0;
}

RUNTIME int bcmp(const void* a, const void* b, usize size) {
    return memcmp(a, b, size);
}

RUNTIME usize strlen(const char* text) {
    usize size = 0;
    while (text[size])
        size++;
    return size;
}

}  // extern "C"

// 128-bit division, one bit at a time. It is rare enough to be simple.
static u128 divide(u128 a, u128 b, u128& remainder) {
    if (b == 0)
        core::panic("division by zero");
    if ((a >> 64) == 0 && (b >> 64) == 0) {
        remainder = u64(a) % u64(b);
        return u64(a) / u64(b);
    }
    u128 quotient = 0, rest = 0;
    for (int i = 127; i >= 0; i--) {
        bool overflow = rest >> 127;
        rest = rest << 1 | (a >> i & 1);
        if (overflow || rest >= b) {
            rest -= b;
            quotient |= u128(1) << i;
        }
    }
    remainder = rest;
    return quotient;
}

static u128 magnitude(i128 a) {
    return a < 0 ? -u128(a) : u128(a);
}

// Keeps the upper 64 bits, and sets the last one if anything below is lost. Then the
// processor rounds correctly when it converts them.
template <class F>
static F to_float(u128 a) {
    u64 high = u64(a >> 64);
    if (high == 0)
        return static_cast<F>(u64(a));
    int shift = 64 - __builtin_clzll(high);
    u64 top = u64(a >> shift);
    if (a << (128 - shift) != 0)
        top |= 1;
    return static_cast<F>(top) * static_cast<F>(u64(1) << (shift - 1)) * 2;
}

static u128 from_float(f64 a) {
    u64 bits = __builtin_bit_cast(u64, a);
    int exponent = static_cast<int>(bits >> 52 & 0x7ff) - 1075;
    u128 digits = (bits & ((u64(1) << 52) - 1)) | u64(1) << 52;
    if (exponent <= -53 || exponent > 75)
        return 0;
    return exponent < 0 ? digits >> -exponent : digits << exponent;
}

extern "C" {

u128 __udivti3(u128 a, u128 b) {
    u128 remainder;
    return divide(a, b, remainder);
}
u128 __umodti3(u128 a, u128 b) {
    u128 remainder;
    divide(a, b, remainder);
    return remainder;
}
i128 __divti3(i128 a, i128 b) {
    u128 remainder, quotient = divide(magnitude(a), magnitude(b), remainder);
    return i128((a < 0) != (b < 0) ? -quotient : quotient);
}
i128 __modti3(i128 a, i128 b) {
    u128 remainder;
    divide(magnitude(a), magnitude(b), remainder);
    return i128(a < 0 ? -remainder : remainder);
}

f64 __floatuntidf(u128 a) { return to_float<f64>(a); }
f32 __floatuntisf(u128 a) { return to_float<f32>(a); }
f64 __floattidf(i128 a) { return a < 0 ? -to_float<f64>(magnitude(a)) : to_float<f64>(u128(a)); }
f32 __floattisf(i128 a) { return a < 0 ? -to_float<f32>(magnitude(a)) : to_float<f32>(u128(a)); }
u128 __fixunsdfti(f64 a) { return from_float(a); }
u128 __fixunssfti(f32 a) { return from_float(a); }
i128 __fixdfti(f64 a) { return a < 0 ? -i128(from_float(-a)) : i128(from_float(a)); }
i128 __fixsfti(f32 a) { return __fixdfti(a); }

}  // extern "C"
