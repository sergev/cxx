// Exact conversion between decimal and binary numbers, with integers of any size. There are
// faster methods, but none this simple.
module text;

import core;

using core::Str, core::f32, core::f64, core::u128, core::u32, core::u64, core::usize;

namespace text {

Str ParseError::message() const {
    switch (kind) {
    case ParseErrorKind::empty: return "the text is empty";
    case ParseErrorKind::invalid: return "the text has the wrong form";
    case ParseErrorKind::out_of_range: return "the value is out of range";
    }
    return "unknown error";
}

core::Result<u128, ParseError> parse_digits(Str digits, u32 base) {
    core::check(base >= 2 && base <= 36, "the base must be from 2 to 36");
    if (digits.is_empty())
        return ParseError{ParseErrorKind::empty};
    u128 result = 0;
    bool overflow = false;
    for (char c : digits) {
        u32 digit = c >= '0' && c <= '9'   ? u32(c - '0')
                    : c >= 'a' && c <= 'z' ? u32(c - 'a' + 10)
                    : c >= 'A' && c <= 'Z' ? u32(c - 'A' + 10)
                                           : 99;
        if (digit >= base)
            return ParseError{ParseErrorKind::invalid};
        overflow |= result > (core::max_of<u128> - digit) / base;
        result = result * base + digit;
    }
    if (overflow)
        return ParseError{ParseErrorKind::out_of_range};
    return result;
}

core::Result<void, ParseError> parse_hex(Str text, core::Span<core::u8> bytes) {
    if (text.size() / 2 != bytes.size() || text.size() % 2 != 0)
        return ParseError{text.is_empty() ? ParseErrorKind::empty : ParseErrorKind::invalid};
    for (usize i = 0; i < bytes.size(); i++) {
        auto byte = parse_digits(text.slice(2 * i, 2 * i + 2), 16);
        if (!byte)
            return byte.error();
        bytes[i] = static_cast<core::u8>(*byte);
    }
    return {};
}

}  // namespace text

namespace {

// A large unsigned integer. 4352 bits are enough for everything below.
class Big {
public:
    explicit Big(u64 value = 0) {
        if (value)
            words_[size_++] = value;
    }

    bool is_zero() const { return size_ == 0; }
    int bit_count() const {
        return size_ == 0 ? 0 : int(size_ * 64) - __builtin_clzll(words_[size_ - 1]);
    }

    void multiply_add(u64 factor, u64 added) {
        u128 carry = added;
        for (usize i = 0; i < size_; i++) {
            carry += u128(words_[i]) * factor;
            words_[i] = u64(carry);
            carry >>= 64;
        }
        if (carry)
            push(u64(carry));
    }

    void multiply_power_of_10(int exponent) {
        constexpr u64 largest = 10'000'000'000'000'000'000u;  // 10^19
        for (; exponent >= 19; exponent -= 19)
            multiply_add(largest, 0);
        for (; exponent > 0; exponent--)
            multiply_add(10, 0);
    }

    void shift_left(int bits) {
        if (size_ == 0 || bits == 0)
            return;
        usize whole = usize(bits) / 64;
        int part = bits % 64;
        core::check(size_ + whole + 1 <= capacity, "Big is too small");
        words_[size_ + whole] = 0;
        for (usize i = size_; i-- > 0;) {
            u64 word = words_[i];
            if (part)
                words_[i + whole + 1] |= word >> (64 - part);
            words_[i + whole] = word << part;
        }
        for (usize i = 0; i < whole; i++)
            words_[i] = 0;
        size_ += whole + 1;
        trim();
    }

    // The sign of a - b.
    static int compare(const Big& a, const Big& b) {
        if (a.size_ != b.size_)
            return a.size_ < b.size_ ? -1 : 1;
        for (usize i = a.size_; i-- > 0;)
            if (a.words_[i] != b.words_[i])
                return a.words_[i] < b.words_[i] ? -1 : 1;
        return 0;
    }

    void add(const Big& other) {
        while (size_ < other.size_)
            push(0);
        u128 carry = 0;
        for (usize i = 0; i < size_; i++) {
            carry += u128(words_[i]) + (i < other.size_ ? other.words_[i] : 0);
            words_[i] = u64(carry);
            carry >>= 64;
        }
        if (carry)
            push(u64(carry));
    }

    // `other` must not be larger.
    void subtract(const Big& other) {
        u64 borrow = 0;
        for (usize i = 0; i < size_; i++) {
            u128 taken = u128(i < other.size_ ? other.words_[i] : 0) + borrow;
            borrow = words_[i] < taken;
            words_[i] -= u64(taken);
        }
        trim();
    }

    // Divides by `divisor`, which must be more than a tenth of this. Keeps the remainder.
    int divide_small(const Big& divisor) {
        int quotient = 0;
        for (; compare(*this, divisor) >= 0; quotient++)
            subtract(divisor);
        return quotient;
    }

private:
    static constexpr usize capacity = 68;

    void push(u64 word) {
        core::check(size_ < capacity, "Big is too small");
        words_[size_++] = word;
    }
    void trim() {
        while (size_ > 0 && words_[size_ - 1] == 0)
            size_--;
    }

    u64 words_[capacity];
    usize size_ = 0;
};

// The layout of a floating-point type.
template <class T> struct Layout;
template <> struct Layout<f64> {
    using Bits = u64;
    static constexpr int digits = 53;  // including the first one, which is not stored
    static constexpr int bias = 1075;  // value = digits * 2^(stored exponent - bias)
    static constexpr int max_exponent = 2047;
    static constexpr int exact_power_of_10 = 22;
};
template <> struct Layout<f32> {
    using Bits = u32;
    static constexpr int digits = 24;
    static constexpr int bias = 150;
    static constexpr int max_exponent = 255;
    static constexpr int exact_power_of_10 = 10;
};

template <class T> T power_of_10(int exponent) {
    T result = 1;
    for (; exponent > 0; exponent--)
        result *= 10;
    return result;
}

// Rounds quotient * 2^-shift to the nearest value, or to the even one in the middle between
// two. `inexact` means that the true value is a little larger. Returns infinity if it is too
// large. The quotient must have more bits than T has digits.
template <class T> T assemble(u64 quotient, int shift, bool inexact) {
    using L = Layout<T>;
    int bits = 64 - __builtin_clzll(quotient);
    int exponent = bits - L::digits - shift + L::bias;  // as it would be stored
    int dropped = bits - L::digits;
    if (exponent < 1) {
        // Too small for the full number of digits.
        dropped += 1 - exponent;
        exponent = 1;
    }
    if (dropped > bits)
        return 0;
    u64 kept = dropped == 64 ? 0 : quotient >> dropped;
    u64 rest = dropped == 64 ? quotient : quotient & ((u64(1) << dropped) - 1);
    u64 half = u64(1) << (dropped - 1);
    if (rest > half || (rest == half && (inexact || (kept & 1))))
        kept++;
    // If rounding gives one more digit, the addition increments the exponent. Without the
    // first digit, it makes the exponent 0, which is right for such small numbers.
    u64 result = (u64(exponent - 1) << (L::digits - 1)) + kept;
    u64 infinity = u64(L::max_exponent) << (L::digits - 1);
    return __builtin_bit_cast(T, static_cast<typename L::Bits>(core::min(result, infinity)));
}

// digits * 10^exponent
template <class T> T from_decimal(const Big& digits, int exponent) {
    Big numerator = digits, denominator(1);
    if (exponent >= 0)
        numerator.multiply_power_of_10(exponent);
    else
        denominator.multiply_power_of_10(-exponent);

    // Shift so that the quotient has one or two bits more than needed.
    int shift = Layout<T>::digits + 2 - (numerator.bit_count() - denominator.bit_count());
    if (shift > 0)
        numerator.shift_left(shift);
    else
        denominator.shift_left(-shift);
    constexpr int steps = Layout<T>::digits + 3;
    denominator.shift_left(steps - 1);
    u64 quotient = 0;
    for (int i = 0; i < steps; i++) {
        quotient <<= 1;
        if (Big::compare(numerator, denominator) >= 0) {
            numerator.subtract(denominator);
            quotient |= 1;
        }
        numerator.shift_left(1);
    }
    return assemble<T>(quotient, shift, !numerator.is_zero());
}

template <class T> core::Result<T, text::ParseError> parse_float(Str text) {
    using text::ParseError, text::ParseErrorKind;
    if (text.is_empty())
        return ParseError{ParseErrorKind::empty};
    usize at = 0;
    auto peek = [&] { return at < text.size() ? text.data()[at] : '\0'; };
    auto is_digit = [](char c) { return c >= '0' && c <= '9'; };

    T sign = peek() == '-' ? T(-1) : T(1);
    if (peek() == '-' || peek() == '+')
        at++;
    Str rest = text.slice_from(at);
    if (rest == "inf")
        return sign * static_cast<T>(__builtin_inf());
    if (rest == "nan")
        return static_cast<T>(__builtin_nan(""));

    // More digits than this cannot change the result, except by not being zero.
    constexpr int max_digits = 800;
    Big digits;
    u64 small = 0;  // the same as `digits`, if there are at most 19
    int count = 0, exponent = 0;
    bool any = false, more = false, after_point = false;
    for (;; at++) {
        char c = peek();
        if (c == '.' && !after_point) {
            after_point = true;
            continue;
        }
        if (!is_digit(c))
            break;
        any = true;
        if (count < max_digits) {
            if (count > 0 || c != '0') {
                digits.multiply_add(10, 0);
                digits.add(Big(u64(c - '0')));
                small = small * 10 + u64(c - '0');
                count++;
            }
            exponent -= after_point;
        } else {
            more |= c != '0';
            exponent += !after_point;
        }
        // Avoid overflow with texts of absurd length.
        exponent = core::max(core::min(exponent, 1'000'000), -1'000'000);
    }
    if (!any)
        return ParseError{rest.is_empty() ? ParseErrorKind::empty : ParseErrorKind::invalid};
    if (peek() == 'e' || peek() == 'E') {
        at++;
        bool negative = peek() == '-';
        if (peek() == '-' || peek() == '+')
            at++;
        if (!is_digit(peek()))
            return ParseError{ParseErrorKind::invalid};
        int written = 0;
        for (; is_digit(peek()); at++)
            written = core::min(written * 10 + (peek() - '0'), 10'000'000);
        exponent += negative ? -written : written;
    }
    if (at != text.size())
        return ParseError{ParseErrorKind::invalid};

    if (count == 0 || count + exponent < -400)
        return sign * T(0);
    if (count + exponent > 400)
        return ParseError{ParseErrorKind::out_of_range};
    constexpr int exact = Layout<T>::exact_power_of_10;
    if (count <= 19 && small < (u64(1) << Layout<T>::digits) && exponent >= -exact &&
        exponent <= exact) {
        // Both numbers are exact, so the processor rounds only once.
        T value = static_cast<T>(small);
        return sign * (exponent < 0 ? value / power_of_10<T>(-exponent)
                                    : value * power_of_10<T>(exponent));
    }
    if (more) {
        digits.multiply_add(10, 1);
        exponent--;
    }
    T value = from_decimal<T>(digits, exponent);
    if (value == static_cast<T>(__builtin_inf()))
        return ParseError{ParseErrorKind::out_of_range};
    return sign * value;
}

// A number as a fraction, scaled by a power of 10 so that it is at least 0.1 and less than 1.
struct Fraction {
    Big numerator, denominator;
    // Half of the distance to the next smaller and the next larger number, times denominator.
    Big below, above;
    int exponent;
    bool is_even;  // then the middle between two numbers is rounded to this one
};

// `value` must be positive and finite. `by_distance` tells whether numbers that are closer to
// `value` than to its neighbours count as `value` for the scale.
template <class T> Fraction make_fraction(T value, bool by_distance) {
    using L = Layout<T>;
    u64 bits = __builtin_bit_cast(typename L::Bits, value);
    bits &= (u64(1) << (sizeof(T) * 8 - 1)) - 1;
    int exponent = static_cast<int>(bits >> (L::digits - 1));
    u64 first_digit = u64(1) << (L::digits - 1);
    u64 digits = bits & (first_digit - 1);
    // Below a power of two, the numbers are twice as dense.
    bool is_boundary = digits == 0 && exponent > 1;
    if (exponent == 0)
        exponent = 1;
    else
        digits |= first_digit;
    exponent -= L::bias;

    // Everything is multiplied by 2, or by 4 at a boundary, to make the half distances whole.
    int extra = is_boundary ? 2 : 1;
    Fraction f{Big(digits), Big(1), Big(1), Big(1), 0, digits % 2 == 0};
    f.numerator.shift_left(core::max(exponent, 0) + extra);
    f.denominator.shift_left(core::max(-exponent, 0) + extra);
    f.below.shift_left(core::max(exponent, 0));
    f.above.shift_left(core::max(exponent, 0) + extra - 1);

    // An estimate that is right or one too small. 1233 / 4096 is log10(2), rounded.
    int magnitude = exponent + 64 - __builtin_clzll(digits) - 1;
    f.exponent = magnitude * 1233 >> 12;
    if (f.exponent >= 0) {
        f.denominator.multiply_power_of_10(f.exponent);
    } else {
        f.numerator.multiply_power_of_10(-f.exponent);
        f.below.multiply_power_of_10(-f.exponent);
        f.above.multiply_power_of_10(-f.exponent);
    }
    for (;;) {
        Big upper = f.numerator;
        if (by_distance)
            upper.add(f.above);
        int order = Big::compare(upper, f.denominator);
        if (order < 0 || (order == 0 && by_distance && !f.is_even))
            return f;
        f.denominator.multiply_add(10, 0);
        f.exponent++;
    }
}

template <class T> text::Decimal shortest(T value) {
    text::Decimal result;
    result.size = 0;
    result.exponent = 0;
    if (value == 0)
        return result;
    Fraction f = make_fraction(value, true);
    result.exponent = f.exponent;
    for (;;) {
        f.numerator.multiply_add(10, 0);
        f.below.multiply_add(10, 0);
        f.above.multiply_add(10, 0);
        int digit = f.numerator.divide_small(f.denominator);
        // Stop when the digits so far, or with the last one incremented, are close enough.
        int low = Big::compare(f.numerator, f.below);
        Big upper = f.numerator;
        upper.add(f.above);
        int high = Big::compare(upper, f.denominator);
        bool can_stop_low = low < 0 || (low == 0 && f.is_even);
        bool can_stop_high = high > 0 || (high == 0 && f.is_even);
        if (can_stop_low || can_stop_high) {
            if (can_stop_low && can_stop_high) {
                // Both are close enough, so take the closer one, or the even one.
                f.numerator.shift_left(1);
                int order = Big::compare(f.numerator, f.denominator);
                can_stop_low = order < 0 || (order == 0 && digit % 2 == 0);
            }
            result.digits[result.size++] = static_cast<char>('0' + digit + !can_stop_low);
            return result;
        }
        result.digits[result.size++] = static_cast<char>('0' + digit);
    }
}

}  // namespace

namespace text {

core::Result<f32, ParseError> parse_f32(Str text) { return parse_float<f32>(text); }
core::Result<f64, ParseError> parse_f64(Str text) { return parse_float<f64>(text); }

Decimal shortest_decimal(f64 value) { return shortest(value); }
Decimal shortest_decimal(f32 value) { return shortest(value); }

Decimal rounded_decimal(f64 value, usize decimals) {
    core::check(decimals <= Decimal::max_decimals, "too many digits after the point");
    Decimal result;
    result.size = 0;
    result.exponent = 0;
    if (value == 0)
        return result;
    Fraction f = make_fraction(value, false);
    int count = f.exponent + static_cast<int>(decimals);
    if (count < 0)
        return result;
    result.exponent = f.exponent;
    for (int i = 0; i < count; i++) {
        f.numerator.multiply_add(10, 0);
        result.digits[result.size++] =
            static_cast<char>('0' + f.numerator.divide_small(f.denominator));
    }
    // Round to the nearest, or to an even digit.
    f.numerator.shift_left(1);
    int order = Big::compare(f.numerator, f.denominator);
    bool is_odd = result.size > 0 && (result.digits[result.size - 1] - '0') % 2 == 1;
    if (order < 0 || (order == 0 && !is_odd))
        return result;
    for (usize i = result.size; i-- > 0;) {
        if (result.digits[i] != '9') {
            result.digits[i]++;
            return result;
        }
        result.digits[i] = '0';
    }
    // 9.99 became 10.0: the digits are all zero now.
    for (usize i = result.size; i > 0; i--)
        result.digits[i] = result.digits[i - 1];
    result.digits[0] = '1';
    result.size++;
    result.exponent++;
    return result;
}

}  // namespace text
