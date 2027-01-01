module fmt;

import core;
import text;

using namespace core;
using fmt::Align, fmt::Formatter, fmt::Spec;

void not_a_constant() {
    panic("the format text is wrong");
}

void format_arguments(fmt::Sink sink, Str format, Span<const Argument> arguments) {
    usize next = 0, start = 0;
    auto write_until = [&](usize end) {
        if (end > start)
            sink.write(sink.target, format.slice(start, end));
    };
    for (usize i = 0; i < format.size();) {
        char c = format.data()[i++];
        if (c != '{' && c != '}')
            continue;
        if (i < format.size() && format.data()[i] == c) {
            write_until(i);  // with the first of the two braces
            start = ++i;
            continue;
        }
        write_until(i - 1);
        const Argument& argument = arguments[next++];
        ParsedSpec parsed = parse_spec(format, i, argument.category);
        if (parsed.has_width_argument) {
            const Argument& width = arguments[next++];
            parsed.spec.width = width.width(width.value);
        }
        Formatter out(sink, parsed.spec);
        argument.write(out, argument.value);
        start = i = parsed.end;
    }
    write_until(format.size());
}

void fmt::format_to(Formatter& out, const ByteCount& bytes) {
    if (bytes.count < 1000)
        return out.print("{} {}", bytes.count, bytes.count == 1 ? Str("byte") : Str("bytes"));
    f64 value = static_cast<f64>(bytes.count);
    constexpr Str units[] = {"KB", "MB", "GB", "TB", "PB", "EB"};
    usize unit = 0;
    // Not "1000.0 KB", which is what 999.96 would become.
    for (value /= 1000; value >= 999.95; value /= 1000)
        unit++;
    out.print("{:.1} {}", value, units[unit]);
}

void Formatter::fill(usize count) {
    char block[32];
    __builtin_memset(block, spec_.fill, sizeof block);
    for (; count > 0; count -= min(count, sizeof block))
        write(Str(block, min(count, sizeof block)));
}

void Formatter::write_padded(Str text, Align normal_align) {
    usize size = spec_.width == 0 ? 0 : text::count_characters(text);
    if (size >= spec_.width) {
        write(text);
        return;
    }
    usize missing = spec_.width - size;
    Align align = spec_.align == Align::normal ? normal_align : spec_.align;
    usize before = align == Align::left ? 0 : align == Align::right ? missing : missing / 2;
    fill(before);
    write(text);
    fill(missing - before);
}

// A number without its sign, which is added together with the padding.
static void write_number(Formatter& out, Str digits, bool negative) {
    const Spec& spec = out.spec();
    Str sign = negative ? Str("-") : spec.plus ? Str("+") : Str();
    if (spec.zeros) {
        out.write(sign);
        for (usize size = sign.size() + digits.size(); size < spec.width; size++)
            out.write("0");
        out.write(digits);
    } else if (sign.is_empty()) {
        out.write_padded(digits, Align::right);
    } else {
        text::String whole = text::concat(sign, digits);
        out.write_padded(whole, Align::right);
    }
}

void write_value(Formatter& out, Str value) {
    out.write_padded(value);
}

void write_value(Formatter& out, char32_t value) {
    text::String text;
    bool is_valid = value <= 0x10ffff && (value < 0xd800 || value >= 0xe000);
    text.push(is_valid ? value : text::replacement_character);
    out.write_padded(text);
}

void write_value(Formatter& out, bool value) {
    out.write_padded(value ? Str("true") : Str("false"));
}

void write_value(Formatter& out, const void* value) {
    char digits[18];
    usize start = sizeof digits;
    usize address = reinterpret_cast<usize>(value);
    do
        digits[--start] = "0123456789abcdef"[address % 16];
    while (address /= 16);
    digits[--start] = 'x';
    digits[--start] = '0';
    out.write_padded(Str(digits + start, sizeof digits - start), Align::right);
}

void write_integer(Formatter& out, u128 magnitude, bool negative) {
    char type = out.spec().type;
    u32 base = type == 'x' || type == 'X' ? 16 : type == 'b' ? 2 : type == 'o' ? 8 : 10;
    const char* symbols = type == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
    char digits[128];
    usize start = sizeof digits;
    // Most numbers fit into 64 bits, for which division is much faster.
    for (; magnitude >> 64 != 0; magnitude /= base)
        digits[--start] = symbols[u32(magnitude % base)];
    u64 rest = u64(magnitude);
    do
        digits[--start] = symbols[rest % base];
    while (rest /= base);
    write_number(out, Str(digits + start, sizeof digits - start), negative);
}

// 0.digits * 10^exponent as "123.45", with at least `decimals` digits after the point.
static void append_plain(text::String& result, const text::Decimal& d, usize decimals) {
    i32 size = static_cast<i32>(d.size), point = d.size == 0 ? 0 : d.exponent;
    auto digit = [&](i32 i) { return i >= 0 && i < size ? d.digits[i] : '0'; };
    if (point <= 0)
        result.push('0');
    for (i32 i = 0; i < point; i++)
        result.push(digit(i));
    i32 after = max(static_cast<i32>(decimals), size - point);
    if (after > 0)
        result.push('.');
    for (i32 i = 0; i < after; i++)
        result.push(digit(point + i));
}

static void append_integer(text::String& result, i32 value) {
    fmt::append(result, "{}", value);
}

template <class T> static void write_float(Formatter& out, T value) {
    bool negative = __builtin_signbit(value);
    if (value != value) {
        out.write_padded("nan", Align::right);
        return;
    }
    text::String digits;
    if (__builtin_isinf(value)) {
        // Zeros in front of "inf" would make no sense.
        out.write_padded(negative ? Str("-inf") : out.spec().plus ? Str("+inf") : Str("inf"),
                         Align::right);
        return;
    }
    if (i32 decimals = out.spec().decimals; decimals >= 0) {
        append_plain(digits, text::rounded_decimal(value, usize(decimals)), usize(decimals));
    } else {
        text::Decimal d = text::shortest_decimal(value);
        bool is_plain = d.size == 0 || (d.exponent > -4 && d.exponent <= 16);
        if (is_plain && out.spec().type != 'e') {
            append_plain(digits, d, 1);
        } else if (d.size == 0) {
            digits.append("0e0");
        } else {
            digits.push(d.digits[0]);
            if (d.size > 1) {
                digits.push('.');
                digits.append(Str(d.digits + 1, d.size - 1));
            }
            digits.push('e');
            append_integer(digits, d.exponent - 1);
        }
    }
    write_number(out, digits, negative);
}

void write_value(Formatter& out, f32 value) { write_float(out, value); }
void write_value(Formatter& out, f64 value) { write_float(out, value); }
