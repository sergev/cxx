// Operations on the bits of unsigned integers.
export module math:bits;

import core;

export namespace math {

using core::Option, core::u32, core::UnsignedInteger;

template <UnsignedInteger T> inline constexpr u32 bit_count = sizeof(T) * 8;

// How many bits are 1.
template <UnsignedInteger T> constexpr u32 count_ones(T value) {
    return static_cast<u32>(__builtin_popcountg(value));
}
// How many bits before the highest 1, and after the lowest 1. For 0, all of them.
template <UnsignedInteger T> constexpr u32 leading_zeros(T value) {
    return static_cast<u32>(__builtin_clzg(value, static_cast<int>(bit_count<T>)));
}
template <UnsignedInteger T> constexpr u32 trailing_zeros(T value) {
    return static_cast<u32>(__builtin_ctzg(value, static_cast<int>(bit_count<T>)));
}
// How many bits are needed to write the number. 0 for 0.
template <UnsignedInteger T> constexpr u32 bit_width(T value) {
    return bit_count<T> - leading_zeros(value);
}

// Moves the bits; those that leave at one end come back at the other.
template <UnsignedInteger T> constexpr T rotate_left(T value, u32 count) {
    count %= bit_count<T>;
    return count == 0 ? value : static_cast<T>(value << count | value >> (bit_count<T> - count));
}
template <UnsignedInteger T> constexpr T rotate_right(T value, u32 count) {
    return rotate_left(value, bit_count<T> - count % bit_count<T>);
}

// Turns the order of the bytes around.
template <UnsignedInteger T> constexpr T swap_bytes(T value) {
    T result = 0;
    for (u32 i = 0; i < sizeof(T); i++)
        result = static_cast<T>(result | (value >> 8 * i & 0xff) << 8 * (sizeof(T) - 1 - i));
    return result;
}

template <UnsignedInteger T> constexpr bool is_power_of_two(T value) {
    return value != 0 && (value & (value - 1)) == 0;
}
// The smallest power of two that is not less, if it fits into T.
template <UnsignedInteger T> constexpr Option<T> next_power_of_two(T value) {
    u32 width = value <= 1 ? 0 : bit_width(static_cast<T>(value - 1));
    if (width == bit_count<T>)
        return core::none;
    return static_cast<T>(T(1) << width);
}

}  // namespace math
