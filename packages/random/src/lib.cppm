// Package `random`: random numbers.
//
//     auto dice = random::Generator::create();
//     i32 points = dice.in_range(1, 7);
//
//     random::Secure secure;            // for passwords, keys and the like
//     secure.fill(key);
//
// `Generator` is fast, but whoever sees enough of its numbers can calculate the next ones.
// `Secure` asks the system, whose numbers nobody can predict. Both have the functions of
// `Source`.
export module random;

import core;
import sys;

export namespace random {

using core::f64, core::Location, core::Option, core::Span, core::u64, core::u8, core::usize;

// What can be done with random bits. All results are equally likely, without the small errors
// of `next() % n`.
class Source {
public:
    // A number below `limit`. Panics if that is 0.
    template <class Self>
    u64 below(this Self&& self, u64 limit, Location at = Location::here()) {
        core::check(limit != 0, "there is no number below 0", at);
        // The upper half of the product is the result. Some results would be more likely, so
        // reject the numbers that are left over. (D. Lemire, "Fast random integer generation
        // in an interval")
        core::u128 product = core::u128(self.next()) * limit;
        if (static_cast<u64>(product) < limit) {
            u64 left_over = -limit % limit;
            while (static_cast<u64>(product) < left_over)
                product = core::u128(self.next()) * limit;
        }
        return static_cast<u64>(product >> 64);
    }
    // An integer from `start` up to, but not including, `end`. Panics if there is none.
    template <class Self, core::Integer T>
        requires(sizeof(T) <= 8)
    T in_range(this Self&& self, T start, core::Identity<T> end, Location at = Location::here()) {
        core::check(start < end, "the range is empty", at);
        return static_cast<T>(static_cast<u64>(start) +
                              self.below(static_cast<u64>(end) - static_cast<u64>(start), at));
    }
    // A number from 0 up to, but not including, 1. A multiple of 2^-53.
    template <class Self>
    f64 real(this Self&& self) {
        return static_cast<f64>(self.next() >> 11) * 0x1p-53;
    }
    // True with the given probability: always for 1, and never for 0.
    template <class Self>
    bool chance(this Self&& self, f64 probability) {
        return self.real() < probability;
    }

    // Brings elements into a random order. Accepts everything that converts to Span.
    template <class Self, class C>
    void shuffle(this Self&& self, C&& elements) {
        Span s(elements);
        for (usize i = s.size(); i > 1; i--)
            if (usize other = self.below(i); other != i - 1)
                core::swap(s.data()[i - 1], s.data()[other]);
    }
    // One of the elements, or nothing if there are none.
    template <class Self, class C>
    auto choose(this Self&& self, C&& elements)
        -> Option<core::RemoveReference<decltype(*Span(elements).data())>&> {
        Span s(elements);
        if (s.is_empty())
            return core::none;
        return s.data()[self.below(s.size())];
    }

    template <class Self>
    void fill(this Self&& self, Span<u8> buffer) {
        for (usize i = 0; i < buffer.size();) {
            u64 bits = self.next();
            for (int k = 0; k < 8 && i < buffer.size(); k++, bits >>= 8)
                buffer.data()[i++] = static_cast<u8>(bits);
        }
    }
};

// A fast generator: xoshiro256++ by D. Blackman and S. Vigna. Not for secrets.
//
// The same seed gives the same numbers on every system, so a test or a simulation can be
// repeated.
class Generator : public Source {
public:
    // Starts with random bits from the system.
    static Generator create();
    explicit Generator(u64 seed);

    // 64 random bits.
    u64 next() {
        u64 result = rotate(state_[0] + state_[3], 23) + state_[0];
        u64 t = state_[1] << 17;
        state_[2] ^= state_[0];
        state_[3] ^= state_[1];
        state_[1] ^= state_[2];
        state_[0] ^= state_[3];
        state_[2] ^= t;
        state_[3] = rotate(state_[3], 45);
        return result;
    }

    // Another generator with different numbers, for example for another thread.
    Generator split() { return Generator(next()); }

private:
    static u64 rotate(u64 value, int count) { return value << count | value >> (64 - count); }
    u64 state_[4];
};

// Random bits from the system, good enough for secrets. Much slower.
class Secure : public Source {
public:
    Secure() = default;
    Secure(const Secure&) = delete;  // two copies would give the same numbers

    u64 next() {
        u64 result;
        fill({reinterpret_cast<u8*>(&result), sizeof result});
        return result;
    }
    void fill(Span<u8> buffer) { sys::random_bytes(buffer); }
};

}  // namespace random
