module toml;

import core;
import collections;
import fmt;
import text;
import time;

using core::u32, core::u8, core::usize;

namespace toml {

template <class Self>
static auto find_member(Self& table, Str key) -> Option<Self&> {
    for (auto& member : table.members)
        if (member.key == key)
            return member;
    return core::none;
}

Option<const Value&> Value::find(Str wanted) const { return find_member(*this, wanted); }
Option<Value&> Value::find(Str wanted) { return find_member(*this, wanted); }

Str name(Kind kind) {
    switch (kind) {
    case Kind::string: return "a string";
    case Kind::integer: return "an integer";
    case Kind::floating: return "a floating-point number";
    case Kind::boolean: return "true or false";
    case Kind::date_time: return "a date and time with an offset";
    case Kind::local_date_time: return "a date and time without an offset";
    case Kind::date: return "a date";
    case Kind::time: return "a time of day";
    case Kind::array: return "an array";
    case Kind::table: return "a table";
    }
    return "";
}

static bool is_digit(char c) { return c >= '0' && c <= '9'; }
static bool is_letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
static bool is_bare(char c) { return is_letter(c) || is_digit(c) || c == '_' || c == '-'; }

template <class T> using Result = core::Result<T, Error>;

// Numbers and times. These functions return false if the word is something else.

// Takes digits, which may have single underscores between them, from the start of `rest`.
static bool take_digits(Str& rest, String& digits) {
    usize size = 0;
    while (size < rest.size() &&
           (is_digit(rest[size]) ||
            (rest[size] == '_' && size > 0 && rest[size - 1] != '_' && size + 1 < rest.size() &&
             is_digit(rest[size + 1])))) {
        if (rest[size] != '_')
            digits.push(rest[size]);
        size++;
    }
    rest = rest.slice_from(size);
    return size > 0;
}

// 0x12_ab, 0o17 or 0b101
static bool read_with_base(Str digits, u32 base, Value& result, bool& is_too_large) {
    String clean;
    for (usize i = 0; i < digits.size(); i++) {
        if (digits[i] != '_')
            clean.push(digits[i]);
        else if (i == 0 || digits[i - 1] == '_' || i + 1 == digits.size())
            return false;
    }
    if (clean.is_empty() || !(is_digit(clean[0]) || is_letter(clean[0])))  // no sign
        return false;
    auto number = text::parse<i64>(clean, base);
    is_too_large = !number && number.error().kind == text::ParseErrorKind::out_of_range;
    if (number)
        result.integer = *number;
    result.kind = Kind::integer;
    return number || is_too_large;
}

static bool read_number(Str word, Value& result, bool& is_too_large) {
    if (word.size() > 2 && word[0] == '0')
        if (u32 base = word[1] == 'x' ? 16 : word[1] == 'o' ? 8 : word[1] == 'b' ? 2 : 0)
            return read_with_base(word.slice_from(2), base, result, is_too_large);

    String clean;
    Str rest = word;
    if (word[0] == '+' || word[0] == '-') {
        if (word[0] == '-')
            clean.push('-');
        rest = word.slice_from(1);
    }
    bool is_floating = rest == "inf" || rest == "nan";
    if (is_floating) {
        clean.append(rest);
    } else {
        const Str digits = rest;
        if (!take_digits(rest, clean) || (digits[0] == '0' && digits.size() - rest.size() > 1))
            return false;
        if (auto fraction = text::strip_prefix(rest, ".")) {
            is_floating = true;
            clean.push('.');
            rest = *fraction;
            if (!take_digits(rest, clean))
                return false;
        }
        if (!rest.is_empty() && (rest[0] == 'e' || rest[0] == 'E')) {
            is_floating = true;
            clean.push('e');
            rest = rest.slice_from(1);
            if (!rest.is_empty() && (rest[0] == '+' || rest[0] == '-')) {
                clean.push(rest[0]);
                rest = rest.slice_from(1);
            }
            if (!take_digits(rest, clean))
                return false;
        }
        if (!rest.is_empty())
            return false;
    }
    if (is_floating) {
        auto number = text::parse<f64>(clean);
        is_too_large = !number;
        result.kind = Kind::floating;
        result.floating = number.value_or(0);
    } else {
        auto number = text::parse<i64>(clean);
        is_too_large = !number;
        result.kind = Kind::integer;
        result.integer = number.value_or(0);
    }
    return true;
}

static bool starts_with_date(Str word) {
    return word.size() > 4 && is_digit(word[0]) && is_digit(word[1]) && is_digit(word[2]) &&
           is_digit(word[3]) && word[4] == '-';
}
static bool starts_with_time(Str word) { return word.size() > 2 && word[2] == ':'; }

static bool read_time(Str text, TimeOfDay& result) {
    // There is no place for more than nanoseconds. The rest is dropped, as TOML demands.
    usize size = text.size();
    if (auto point = text::position_of(text, ".")) {
        for (char c : text.slice_from(*point + 1))
            if (!is_digit(c))
                return false;
        size = core::min(size, *point + 10);
    }
    auto time = TimeOfDay::parse(text.slice(0, size));
    if (time)
        result = *time;
    return bool(time);
}

// A date, a time of day, or both with or without an offset.
static bool read_moment(Str word, Value& result) {
    result.kind = Kind::time;
    if (starts_with_date(word)) {
        const usize size = core::min(word.size(), 10);
        auto date = Date::parse(word.slice(0, size));
        if (!date)
            return false;
        result.date = *date;
        result.kind = Kind::date;
        if (word.size() == size)
            return true;
        if (word[size] != 'T' && word[size] != 't' && word[size] != ' ')
            return false;
        result.kind = Kind::local_date_time;
        word = word.slice_from(size + 1);
        for (usize i = 0; i < word.size(); i++) {
            const char c = word[i];
            if (c != 'Z' && c != 'z' && c != '+' && c != '-')
                continue;
            const Str offset = word.slice_from(i + 1);
            TimeOfDay difference;
            if (c == 'Z' || c == 'z' ? !offset.is_empty()
                                     : offset.size() != 5 || !read_time(offset, difference))
                return false;
            const i32 minutes = difference.hour() * 60 + difference.minute();
            result.offset_minutes = c == '-' ? -minutes : minutes;
            result.kind = Kind::date_time;
            word = word.slice(0, i);
            break;
        }
    }
    return read_time(word, result.time);
}

class Parser {
    using Origin = Value::Origin;

public:
    explicit Parser(Str text) : text_(text::strip_prefix(text, "\ufeff").value_or(text)) {}

    Result<Value> document() {
        Value root;
        Value* table = &root;
        for (;;) {
            skip_lines();
            if (at_end())
                return root;
            if (peek() == '[') {
                auto r = header(root);
                if (!r)
                    return core::move(r).error();
                table = *r;
            } else if (auto r = member(*table); !r) {
                return core::move(r).error();
            }
            skip_spaces();
            if (!at_end() && peek() != '\n')
                return error("expected the end of the line");
        }
    }

private:
    // For tables and arrays inside each other. Each of them costs some of the stack.
    static constexpr i32 max_depth = 32;

    Str text_;
    usize position_ = 0;
    i32 line_ = 1;
    i32 depth_ = 0;
    bool has_bad_comment_ = false;  // `position_` stays there, where nothing else can begin

    bool at_end() const { return position_ >= text_.size(); }
    char peek(usize offset = 0) const {
        return position_ + offset < text_.size() ? text_.data()[position_ + offset] : '\0';
    }
    bool accept(char c) {
        if (at_end() || peek() != c)
            return false;
        position_++;
        return true;
    }
    // Both forms of the end of a line: "\n" and "\r\n".
    bool accept_line_end() {
        if (peek() == '\r' && peek(1) == '\n')
            position_++;
        if (!accept('\n'))
            return false;
        line_++;
        return true;
    }
    Error error(Str description) const {
        return {String(has_bad_comment_ ? Str("control character in the comment") : description),
                line_};
    }
    // Whether the character can be in a comment or a string.
    bool is_printable() const {
        const u8 c = static_cast<u8>(peek());
        return !at_end() && (c >= 0x20 || c == '\t') && c != 0x7f;
    }

    // Spaces and a comment, up to the end of the line.
    void skip_spaces() {
        while (peek() == ' ' || peek() == '\t')
            position_++;
        if (peek() == '#') {
            while (is_printable())
                position_++;
            has_bad_comment_ = !at_end() && peek() != '\n' && !(peek() == '\r' && peek(1) == '\n');
        }
        if (peek() == '\r' && peek(1) == '\n')
            position_++;
    }

    void skip_lines() {
        for (skip_spaces(); accept_line_end(); skip_spaces()) {}
    }

    // [a.b] or [[a.b]]. Returns the table that the following lines belong to.
    Result<Value*> header(Value& root) {
        accept('[');
        bool is_array = accept('[');
        skip_spaces();
        auto names = path();
        if (!names)
            return core::move(names).error();
        if (!accept(']') || (is_array && !accept(']')))
            return error("expected ']' after the name of the table");
        Value* table = &root;
        for (usize i = 0; i < names->size(); i++) {
            const String& name = (*names)[i];
            const bool last = i + 1 == names->size();
            auto found = table->find(name);
            if (!found) {
                Value created{.line = line_, .key = name.clone(), .origin = Origin::implicit};
                if (last && is_array) {
                    created.kind = Kind::array;
                    created.origin = Origin::list;
                }
                found = table->members.push(core::move(created));
            }
            Value& next = *found;
            Origin allowed = !last ? next.origin : is_array ? Origin::list : Origin::implicit;
            if (next.origin != allowed || next.origin == Origin::value)
                return already_defined(name);
            if (last && is_array)
                next.items.push({.line = line_, .origin = Origin::header});
            else if (last)
                next.origin = Origin::header;
            table = next.kind == Kind::array ? &*next.items.last() : &next;
        }
        return table;
    }

    Error already_defined(Str name) const {
        return error(fmt::format("'{}' is already defined", name));
    }

    // a, or a.b.c, and the spaces after it.
    Result<Vec<String>> path() {
        Vec<String> names;
        for (;;) {
            auto name = key();
            if (!name)
                return core::move(name).error();
            names.push(*core::move(name));
            if (names.size() > max_depth)
                return error("too many nested tables");
            skip_spaces();
            if (!accept('.'))
                return names;
            skip_spaces();
        }
    }

    Result<String> key() {
        if (peek() == '"' || peek() == '\'')
            return string(false);
        usize start = position_;
        while (is_bare(peek()))
            position_++;
        if (position_ == start)
            return error("expected a name");
        return String(text_.slice(start, position_));
    }

    // key = value, or a.b.key = value
    Result<void> member(Value& parent) {
        auto names = path();
        if (!names)
            return core::move(names).error();
        String name = *names->pop();
        if (!accept('='))
            return error(fmt::format("expected '=' after '{}'", name));
        Value* table = &parent;
        for (String& part : *names) {
            auto found = table->find(part);
            if (found && found->origin != Origin::dotted)
                return already_defined(part);
            if (!found)
                found = table->members.push(
                    {.line = line_, .key = core::move(part), .origin = Origin::dotted});
            table = &*found;
        }
        if (table->find(name))
            return already_defined(name);
        skip_spaces();
        const i32 depth = core::exchange(depth_, depth_ + static_cast<i32>(names->size()));
        auto v = value();
        depth_ = depth;
        if (!v)
            return core::move(v).error();
        v->key = core::move(name);
        table->members.push(*core::move(v));
        return {};
    }

    Result<Value> value() {
        Value result{.line = line_};
        char c = peek();
        if (c == '"' || c == '\'') {
            auto s = string(true);
            if (!s)
                return core::move(s).error();
            result.kind = Kind::string;
            result.string = *core::move(s);
            return result;
        }
        if (c == '[' || c == '{') {
            if (++depth_ > max_depth)
                return error("too many nested values");
            auto r = c == '[' ? array() : inline_table();
            depth_--;
            return r;
        }

        const usize start = position_;
        auto skip_word = [&] {
            while (is_bare(peek()) || peek() == '+' || peek() == '.' || peek() == ':')
                position_++;
            return text_.slice(start, position_);
        };
        Str word = skip_word();
        // Between a date and a time there may be a space.
        if (word.size() == 10 && starts_with_date(word) && peek() == ' ' && is_digit(peek(1))) {
            position_++;
            word = skip_word();
        }
        if (word.is_empty())
            return error("expected a value");
        if (word == "true" || word == "false") {
            result.kind = Kind::boolean;
            result.boolean = word == "true";
            return result;
        }
        if (starts_with_date(word) || starts_with_time(word)) {
            if (!read_moment(word, result))
                return error(fmt::format("'{}' is not a date or a time", word));
            return result;
        }
        bool is_too_large = false;
        if (!read_number(word, result, is_too_large))
            return error(fmt::format("'{}' is not a value{}", word,
                                     is_letter(word[0]) ? Str("; texts need quotes") : Str()));
        if (is_too_large)
            return error(fmt::format("the number '{}' is too large", word));
        return result;
    }

    Result<Value> array() {
        Value result{.kind = Kind::array, .line = line_};
        accept('[');
        for (;;) {
            skip_lines();
            if (accept(']'))
                return result;
            auto item = value();
            if (!item)
                return item;
            result.items.push(*core::move(item));
            skip_lines();
            if (!accept(',') && peek() != ']')
                return error("expected ',' or ']' in the array");
        }
    }

    Result<Value> inline_table() {
        Value result{.kind = Kind::table, .line = line_};
        accept('{');
        for (;;) {
            skip_lines();
            if (accept('}'))
                return result;
            if (auto r = member(result); !r)
                return core::move(r).error();
            skip_lines();
            if (!accept(',') && peek() != '}')
                return error("expected ',' or '}' in the table");
        }
    }

    // The character after "\x", "\u" or "\U". Nothing if it is wrong.
    Option<char32_t> character(usize digits) {
        if (position_ + digits > text_.size())
            return core::none;
        u32 code = 0;
        for (char c : text_.slice(position_, position_ + digits)) {
            auto digit = text::parse<u8>(Str(&c, 1), 16);
            if (!digit)
                return core::none;
            code = code * 16 + *digit;
        }
        position_ += digits;
        if (code > 0x10ffff || (code >= 0xd800 && code < 0xe000))
            return core::none;
        return static_cast<char32_t>(code);
    }

    // In single or double quotes, or in three of them, if it may have several lines.
    Result<String> string(bool can_be_long) {
        const char end = peek();
        const bool is_long = can_be_long && peek(1) == end && peek(2) == end;
        const i32 first_line = line_;
        position_ += is_long ? 3 : 1;
        if (is_long)
            accept_line_end();
        String result;
        for (;;) {
            // Everything up to the next character with a meaning is copied at once.
            usize start = position_;
            while (is_printable() && peek() != end && (peek() != '\\' || end == '\''))
                position_++;
            result.append(text_.slice(start, position_));
            const bool is_line_end = peek() == '\n' || (peek() == '\r' && peek(1) == '\n');
            if (at_end() || (is_line_end && !is_long)) {
                line_ = first_line;
                return error("the string has no closing quote");
            }
            if (accept_line_end()) {
                result.push('\n');
            } else if (accept(end)) {
                if (!is_long)
                    return result;
                // Up to two quotes can be the last characters of the text.
                usize count = 1;
                while (count < 5 && accept(end))
                    count++;
                for (usize i = count < 3 ? 0 : 3; i < count; i++)
                    result.push(end);
                if (count >= 3)
                    return result;
            } else if (!accept('\\')) {
                return error("control character in the string");
            } else if (!is_long || !skip_escaped_lines()) {
                if (auto r = escape(result); !r)
                    return core::move(r).error();
            }
        }
    }

    // After a backslash at the end of a line, everything up to the next text does not count.
    bool skip_escaped_lines() {
        const usize start = position_;
        auto skip = [&] {
            while (peek() == ' ' || peek() == '\t')
                position_++;
            return accept_line_end();
        };
        if (!skip()) {
            position_ = start;
            return false;
        }
        while (skip()) {}
        return true;
    }

    // What follows a backslash.
    Result<void> escape(String& result) {
        const char escape = peek();
        position_++;
        switch (escape) {
        case 'n': result.push('\n'); break;
        case 't': result.push('\t'); break;
        case 'r': result.push('\r'); break;
        case 'b': result.push('\b'); break;
        case 'f': result.push('\f'); break;
        case 'e': result.push('\x1b'); break;
        case '"': result.push('"'); break;
        case '\\': result.push('\\'); break;
        case 'x':
        case 'u':
        case 'U': {
            auto c = character(escape == 'x' ? 2 : escape == 'u' ? 4 : 8);
            if (!c)
                return error("wrong character code in the string");
            result.push(*c);
            break;
        }
        default: return error("unknown escape in the string");
        }
        return {};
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
        if (static_cast<u8>(c) >= 0x20 && c != 0x7f && c != '"' && c != '\\')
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

}  // namespace toml
