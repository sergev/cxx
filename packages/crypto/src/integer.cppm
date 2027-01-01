// Nothing here is exported. Calculating with large numbers modulo another one.
//
// A number is an array of u32. The first element has the size in bits, in a form that is easy to
// use: the number of complete elements times 32, plus the bits of the last one. The others have 31
// bits each, the lowest first. All functions are for numbers with the same size as the modulus,
// and take the same time for all numbers of this size.
//
// In the Montgomery form, a number is multiplied by R = 2^31 to the power of its number of elements,
// modulo m. Then a product needs no division.
export module crypto:integer;

import core;
import :bits;

// How many elements there are, without the first one.
inline usize length_of(const u32* x) { return (x[0] + 31) >> 5; }
// The size of a modulus in bytes.
inline usize byte_size_of(const u32* m) { return (m[0] - (m[0] >> 5) + 7) >> 3; }
inline void set_zero(u32* x, u32 size) {
    *x++ = size;
    __builtin_memset(x, 0, ((size + 31) >> 5) * sizeof *x);
}

// Add or subtract if the condition is 1. In any case return the carry.
u32 add_if(u32 condition, u32* a, const u32* b);
u32 subtract_if(u32 condition, u32* a, const u32* b);
u32 is_zero(const u32* x);

// Reads a number of any size, with the highest byte first. Needs space for 8 * size / 31 + 2
// elements.
void decode(u32* x, Span<const u8> bytes);
// Reads a number that must be less than m, and returns whether it is. If not, x is 0.
u32 decode_below(u32* x, Span<const u8> bytes, const u32* m);
// Writes the lowest bytes, with the highest of them first.
void encode(Span<u8> bytes, const u32* x);
// Divides by 2^count, which is less than 2^31.
void shift_right(u32* x, int count);

// The m0 that the functions below need: -1/m modulo 2^31, or 0 if m is even.
u32 montgomery_factor(const u32* m);
// d = a * b / R. Not in place.
void montgomery_multiply(u32* d, const u32* a, const u32* b, const u32* m, u32 m0);
void to_montgomery(u32* x, const u32* m);
void from_montgomery(u32* x, const u32* m, u32 m0);

// x = x to a secret power. Needs two other arrays.
void power(u32* x, Span<const u8> exponent, const u32* m, u32 m0, u32* t1, u32* t2);
// The same in less time, which depends on the exponent: it must be public, and not 0.
void public_power(u32* x, Span<const u8> exponent, const u32* m, u32 m0, u32* t1, u32* t2);
// x = 1 / x, if m is a prime number whose lowest byte is at least 2.
void invert(u32* x, const u32* m, u32 m0, u32* t1, u32* t2);
