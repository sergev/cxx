// Numbers that stand for values, as hash tables need them.
export module core:hash;

import :types;
import :span;
import :str;

export namespace core {

// Turns a value into a number. Equal values give equal numbers; different ones almost always
// give different numbers. The numbers are the same in every run of a program, but may change
// with the version of this package, so do not store them.
//
// To make a type of your own usable as a key, define this function next to it:
//
//     void hash_to(core::Hasher& hasher, const Point& p) { hasher.add(p.x).add(p.y); }
class Hasher {
public:
    // Adds the next part of the value.
    template <class T> constexpr Hasher& add(const T& value);
    constexpr Hasher& add_bytes(Span<const u8> bytes) {
        return add_data(bytes.data(), bytes.size());
    }

    constexpr u64 finish() const { return mix(state_, 0x9e3779b97f4a7c15); }

private:
    // All 128 bits of the product depend on all bits of both numbers.
    static constexpr u64 mix(u64 a, u64 b) {
        u128 product = u128(a) * b;
        return static_cast<u64>(product) ^ static_cast<u64>(product >> 64);
    }
    constexpr void add_word(u64 word) { state_ = mix(state_ ^ word, 0xd6e8feb86659fd93); }

    template <class Byte>
    constexpr Hasher& add_data(const Byte* data, usize size) {
        u64 word = size;  // so that "a", "b" differs from "ab", ""
        add_word(word);
        for (; size >= 8; size -= 8, data += 8) {
            if consteval {
                word = 0;
                for (usize i = 0; i < 8; i++)
                    word |= u64(static_cast<u8>(data[i])) << 8 * i;
            } else {
                __builtin_memcpy(&word, data, 8);
            }
            add_word(word);
        }
        if (size > 0) {
            word = 0;
            for (usize i = 0; i < size; i++)
                word |= u64(static_cast<u8>(data[i])) << 8 * i;
            add_word(word);
        }
        return *this;
    }

    u64 state_ = 0x2545f4914f6cdd1d;
};

}  // namespace core

template <class T> concept HasHashTo =
    requires(core::Hasher& hasher, const T& value) { hash_to(hasher, value); };

export namespace core {

// Types that `Hasher` accepts. Floating-point numbers are not among them: their rules for
// equality, such as for NaN, make them useless as keys.
template <class T> concept Hashable =
    HasHashTo<T> || ConvertibleTo<const T&, Str> || Integer<T> || Bool<T> || Character<T> ||
    Enum<T> || Pointer<T>;

template <class T>
constexpr Hasher& Hasher::add(const T& value) {
    static_assert(Hashable<T>, "this type needs a function hash_to(core::Hasher&, const T&)");
    if constexpr (HasHashTo<T>) {
        hash_to(*this, value);
    } else if constexpr (ConvertibleTo<const T&, Str>) {
        Str text = value;
        return add_data(text.data(), text.size());
    } else if constexpr (Pointer<T>) {
        add_word(reinterpret_cast<u64>(value));
    } else {
        add_word(static_cast<u64>(value));
        if constexpr (sizeof(T) > 8)
            add_word(static_cast<u64>(static_cast<u128>(value) >> 64));
    }
    return *this;
}

// The hash of one value.
template <Hashable T>
constexpr u64 hash_of(const T& value) {
    return Hasher().add(value).finish();
}

}  // namespace core
