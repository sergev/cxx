// The options inside the braces.
export module fmt:spec;

import core;

export namespace fmt {

using core::Str, core::i32, core::u32, core::usize;

enum class Align : core::u8 { normal, left, center, right };

struct Spec {
    char fill = ' ';
    Align align = Align::normal;
    bool plus = false;
    bool zeros = false;
    u32 width = 0;
    i32 decimals = -1;  // -1 if not given
    char type = '\0';
};

}  // namespace fmt

// What kinds of arguments differ in the options they accept.
enum class Category : core::u8 { text, character, boolean, integer, real, pointer, custom };

struct ParsedSpec {
    fmt::Spec spec;
    core::usize end = 0;          // position after the closing brace
    const char* error = nullptr;
    bool has_width_argument = false;  // the width is the next argument
};

// Parses the options from position `at`, after the opening brace.
constexpr ParsedSpec parse_spec(core::Str text, core::usize at, Category category) {
    using namespace core;
    ParsedSpec result;
    fmt::Spec& spec = result.spec;
    auto peek = [&](usize offset = 0) {
        return at + offset < text.size() ? text.data()[at + offset] : '\0';
    };
    auto align_of = [](char c) {
        return c == '<'   ? fmt::Align::left
               : c == '^' ? fmt::Align::center
               : c == '>' ? fmt::Align::right
                          : fmt::Align::normal;
    };
    auto fail = [&](const char* error) {
        result.error = error;
        return result;
    };
    // At most 9999, which also keeps the result from overflowing.
    auto number = [&](bool& too_large) {
        u32 value = 0;
        for (; peek() >= '0' && peek() <= '9'; at++) {
            value = value * 10 + u32(peek() - '0');
            if (value > 9999) {
                too_large = true;
                value = 0;
            }
        }
        return value;
    };

    bool is_number = category == Category::integer || category == Category::real;
    bool too_large = false;
    if (peek() == ':') {
        at++;
        if (align_of(peek(1)) != fmt::Align::normal) {
            spec.fill = peek();
            if (static_cast<u8>(spec.fill) >= 0x80)
                return fail("the fill character must be ASCII");
            at++;
        }
        spec.align = align_of(peek());
        at += spec.align != fmt::Align::normal;
        if (peek() == '+') {
            spec.plus = true;
            at++;
        }
        if (peek() == '0') {
            spec.zeros = true;
            at++;
        }
        if (peek() == '{' && peek(1) == '}') {
            result.has_width_argument = true;
            at += 2;
        } else {
            spec.width = number(too_large);
        }
        if (peek() == '.') {
            at++;
            if (!(peek() >= '0' && peek() <= '9'))
                return fail("there is no number after '.'");
            spec.decimals = static_cast<i32>(number(too_large));
        }
        if (peek() != '}' && peek() != '\0')
            spec.type = text.data()[at++];
    }
    if (peek() != '}')
        return fail(peek() ? "unknown option in '{}'" : "'{' has no closing '}'");
    result.end = at + 1;

    if (too_large)
        return fail("a number in '{}' is too large");
    if ((spec.plus || spec.zeros) && !is_number)
        return fail("'+' and '0' are only for numbers");
    if (spec.zeros && spec.align != fmt::Align::normal)
        return fail("'0' and an alignment exclude each other");
    if (spec.decimals >= 0 && category != Category::real)
        return fail("decimals are only for floating-point numbers");
    if (spec.decimals > 100)
        return fail("at most 100 decimals are supported");
    if (spec.decimals >= 0 && spec.type)
        return fail("decimals and a type exclude each other");
    bool base = spec.type == 'x' || spec.type == 'X' || spec.type == 'b' || spec.type == 'o';
    if (spec.type && !(base && category == Category::integer) &&
        !(spec.type == 'e' && category == Category::real))
        return fail("this type is unknown, or does not fit the argument");
    return result;
}
