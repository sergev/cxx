module json;

import core;
import collections;
import fmt;
import text;

using core::i32, core::u32, core::u8;

namespace json {

Option<const Value&> Value::find(Str wanted) const {
    for (const Value& member : members)
        if (member.key == wanted)
            return member;
    return core::none;
}

static bool is_digit(char c) { return c >= '0' && c <= '9'; }

template <class T> using Result = core::Result<T, Error>;

class Parser {
public:
    explicit Parser(Str text) : text_(text) {}

    Result<Value> document() {
        auto result = value();
        skip_spaces();
        if (result && position_ != text_.size())
            return error("extra text at the end");
        return result;
    }

private:
    Str text_;
    usize position_ = 0;
    i32 depth_ = 0;

    char peek() const { return position_ < text_.size() ? text_.data()[position_] : '\0'; }
    bool accept(char c) {
        skip_spaces();
        if (position_ >= text_.size() || peek() != c)
            return false;
        position_++;
        return true;
    }
    void skip_spaces() {
        while (peek() == ' ' || peek() == '\n' || peek() == '\r' || peek() == '\t')
            position_++;
    }
    Error error(Str description) const { return {String(description), position_}; }

    Result<Value> value() {
        skip_spaces();
        char c = peek();
        if (c == '"') {
            auto s = string();
            if (!s)
                return core::move(s).error();
            return Value{.kind = Kind::string, .string = *core::move(s)};
        }
        if (c == '{' || c == '[') {
            if (++depth_ > 64)
                return error("too many nested values");
            auto r = c == '{' ? object() : array();
            depth_--;
            return r;
        }
        if (c == '-' || is_digit(c))
            return number();
        usize start = position_;
        while (peek() >= 'a' && peek() <= 'z')
            position_++;
        Str word = text_.slice(start, position_);
        if (word == "null")
            return Value{};
        if (word == "true" || word == "false")
            return Value{.kind = Kind::boolean, .boolean = word == "true"};
        position_ = start;
        return error("expected a value");
    }

    // Skips digits. Returns false if there are none.
    bool skip_digits() {
        usize start = position_;
        while (is_digit(peek()))
            position_++;
        return position_ != start;
    }

    Result<Value> number() {
        usize start = position_;
        if (peek() == '-')
            position_++;
        bool starts_with_zero = peek() == '0';
        usize first = position_;
        bool ok = skip_digits() && !(starts_with_zero && position_ > first + 1);
        if (ok && peek() == '.') {
            position_++;
            ok = skip_digits();
        }
        if (ok && (peek() == 'e' || peek() == 'E')) {
            position_++;
            if (peek() == '+' || peek() == '-')
                position_++;
            ok = skip_digits();
        }
        if (!ok)
            return error("wrong number");
        return Value{.kind = Kind::number, .string = String(text_.slice(start, position_))};
    }

    Result<Value> array() {
        Value result{.kind = Kind::array};
        accept('[');
        if (accept(']'))
            return result;
        for (;;) {
            auto item = value();
            if (!item)
                return item;
            result.items.push(*core::move(item));
            if (accept(']'))
                return result;
            if (!accept(','))
                return error("expected ',' or ']'");
        }
    }

    Result<Value> object() {
        Value result{.kind = Kind::object};
        accept('{');
        if (accept('}'))
            return result;
        for (;;) {
            skip_spaces();
            if (peek() != '"')
                return error("expected a string");
            auto key = string();
            if (!key)
                return core::move(key).error();
            if (!accept(':'))
                return error("expected ':'");
            auto item = value();
            if (!item)
                return item;
            item->key = *core::move(key);
            result.members.push(*core::move(item));
            if (accept('}'))
                return result;
            if (!accept(','))
                return error("expected ',' or '}'");
        }
    }

    Result<String> string() {
        String result;
        position_++;
        for (;;) {
            // Everything up to the next character with a meaning is copied at once.
            usize start = position_;
            while (position_ < text_.size() && peek() != '"' && peek() != '\\' &&
                   static_cast<u8>(peek()) >= 0x20)
                position_++;
            result.append(text_.slice(start, position_));
            if (position_ >= text_.size())
                return error("the string has no closing quote");
            if (peek() == '"') {
                position_++;
                return result;
            }
            if (peek() != '\\')
                return error("control character in the string");
            position_++;
            char escape = peek();
            position_++;
            switch (escape) {
            case '"': case '\\': case '/': result.push(escape); break;
            case 'n': result.push('\n'); break;
            case 't': result.push('\t'); break;
            case 'r': result.push('\r'); break;
            case 'b': result.push('\b'); break;
            case 'f': result.push('\f'); break;
            case 'u': {
                auto c = character();
                if (!c)
                    return error("wrong character code in the string");
                result.push(*c);
                break;
            }
            default:
                position_ = core::min(position_, text_.size());
                return error("unknown escape in the string");
            }
        }
    }

    // Four hexadecimal digits.
    Option<u32> code() {
        if (position_ + 4 > text_.size())
            return core::none;
        u32 result = 0;
        for (char c : text_.slice(position_, position_ + 4)) {
            auto digit = text::parse<u8>(Str(&c, 1), 16);
            if (!digit)
                return core::none;
            result = result * 16 + *digit;
        }
        position_ += 4;
        return result;
    }

    // The character after "\u". One above U+FFFF is written as two codes.
    Option<char32_t> character() {
        auto first = code();
        if (!first || (*first >= 0xdc00 && *first < 0xe000))
            return core::none;
        if (*first < 0xd800 || *first >= 0xe000)
            return static_cast<char32_t>(*first);
        if (position_ + 2 > text_.size() || text_.slice(position_, position_ + 2) != "\\u")
            return core::none;
        position_ += 2;
        auto second = code();
        if (!second || *second < 0xdc00 || *second >= 0xe000)
            return core::none;
        return static_cast<char32_t>(0x10000 + (*first - 0xd800) * 0x400 + (*second - 0xdc00));
    }
};

core::Result<Value, Error> parse(Str text) {
    return Parser(text).document();
}

String quote(Str text) {
    String result("\"");
    usize start = 0;
    for (usize i = 0; i < text.size(); i++) {
        char c = text.data()[i];
        if (static_cast<u8>(c) >= 0x20 && c != '"' && c != '\\')
            continue;
        result.append(text.slice(start, i));
        start = i + 1;
        if (c == '"' || c == '\\')
            fmt::append(result, "\\{}", c);
        else if (c == '\n')
            result.append("\\n");
        else if (c == '\t')
            result.append("\\t");
        else
            fmt::append(result, "\\u{:04x}", static_cast<u8>(c));
    }
    result.append(text.slice_from(start));
    result.push('"');
    return result;
}

}  // namespace json
