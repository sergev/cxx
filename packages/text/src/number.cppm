// Numbers as text.
export module text:number;

import core;

export namespace text {

using core::Str, core::f32, core::f64, core::i32, core::u128, core::usize;

enum class ParseErrorKind : core::u8 { empty, invalid, out_of_range };

// Why a text is not a number, or not another value: all functions called `parse` return this.
struct ParseError {
    ParseErrorKind kind;
    Str message() const;
    friend bool operator==(const ParseError&, const ParseError&) = default;
};

core::Result<u128, ParseError> parse_digits(Str digits, core::u32 base);
// Reads hexadecimal digits, two for each byte, and fills `bytes` with them. The text must have exactly
// so many digits.
core::Result<void, ParseError> parse_hex(Str text, core::Span<core::u8> bytes);
core::Result<f32, ParseError> parse_f32(Str text);
core::Result<f64, ParseError> parse_f64(Str text);

// Parses an integer. The whole text must be digits, after an optional sign. The base is from
// 2 to 36; there are no prefixes such as "0x".
template <core::Integer T>
core::Result<T, ParseError> parse(Str text, core::u32 base = 10) {
    bool negative = !text.is_empty() && text.data()[0] == '-';
    if (negative || (!text.is_empty() && text.data()[0] == '+'))
        text = text.slice_from(1);
    auto digits = parse_digits(text, base);
    if (!digits)
        return digits.error();
    u128 limit = negative ? -static_cast<u128>(core::min_of<T>) : u128(core::max_of<T>);
    if (*digits > limit)
        return ParseError{ParseErrorKind::out_of_range};
    return static_cast<T>(negative ? -*digits : *digits);
}

// Parses a decimal number such as "-1.5e3", "inf" or "nan", and rounds it to the nearest
// value. A number that is too large is an error; one that is too small gives 0.
template <core::Float T>
core::Result<T, ParseError> parse(Str text) {
    if constexpr (core::Same<T, f32>)
        return parse_f32(text);
    else
        return parse_f64(text);
}

// The digits of a number: 0.digits * 10^exponent. For packages that format numbers.
struct Decimal {
    static constexpr usize max_decimals = 100;
    char digits[310 + max_decimals];
    usize size;    // 0 if the number is 0
    i32 exponent;
};

// The fewest digits that give the same number when they are parsed. `value` must be finite;
// its sign is ignored.
Decimal shortest_decimal(f64 value);
Decimal shortest_decimal(f32 value);
// The number rounded to so many digits after the point, at most `max_decimals`.
Decimal rounded_decimal(f64 value, usize decimals);

}  // namespace text
