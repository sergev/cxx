// Nothing here is exported. Bytes and numbers, and decisions that take the same time for both
// answers.
export module crypto:bits;

import core;

using core::i128, core::i32, core::Span, core::u128, core::u16, core::u32;
using core::u64, core::u8, core::usize;

inline u32 load_le32(const u8* p) {
    return u32(p[0]) | u32(p[1]) << 8 | u32(p[2]) << 16 | u32(p[3]) << 24;
}
inline u32 load_be32(const u8* p) {
    return u32(p[0]) << 24 | u32(p[1]) << 16 | u32(p[2]) << 8 | u32(p[3]);
}
inline u64 load_le64(const u8* p) { return u64(load_le32(p)) | u64(load_le32(p + 4)) << 32; }
inline u64 load_be64(const u8* p) { return u64(load_be32(p)) << 32 | u64(load_be32(p + 4)); }
inline void store_le32(u8* p, u32 value) {
    for (int i = 0; i < 4; i++)
        p[i] = static_cast<u8>(value >> 8 * i);
}
inline void store_be32(u8* p, u32 value) {
    for (int i = 0; i < 4; i++)
        p[i] = static_cast<u8>(value >> (24 - 8 * i));
}
inline void store_le64(u8* p, u64 value) {
    for (int i = 0; i < 8; i++)
        p[i] = static_cast<u8>(value >> 8 * i);
}
inline void store_be64(u8* p, u64 value) {
    for (int i = 0; i < 8; i++)
        p[i] = static_cast<u8>(value >> (56 - 8 * i));
}

inline void copy_bytes(void* to, const void* from, usize size) {
    if (size > 0)
        __builtin_memcpy(to, from, size);
}

// A condition is a number that is 0 or 1. Without `hide`, the compiler could find out that it has
// only these values, and use it for a jump.
inline u32 hide(u32 value) {
    asm("" : "+r"(value));
    return value;
}
inline u32 not_(u32 condition) { return condition ^ 1; }
// `yes` if the condition is 1, otherwise `no`.
inline u32 select(u32 condition, u32 yes, u32 no) {
    return no ^ (-hide(condition) & (yes ^ no));
}
inline u32 is_different(u32 a, u32 b) {
    u32 q = a ^ b;
    return (q | -q) >> 31;
}
inline u32 is_equal(u32 a, u32 b) { return not_(is_different(a, b)); }
inline u32 is_greater(u32 a, u32 b) {
    u32 z = b - a;
    return (z ^ ((a ^ b) & (a ^ z))) >> 31;
}
// Copies an array if the condition is 1.
inline void copy_if(u32 condition, u32* to, const u32* from, usize count) {
    for (usize i = 0; i < count; i++)
        to[i] = select(condition, from[i], to[i]);
}
