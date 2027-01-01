module toml;

import core;
import collections;
import fmt;
import text;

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
    case Kind::boolean: return "true or false";
    case Kind::array: return "an array";
    case Kind::table: return "a table";
    }
    return "";
}

static bool is_digit(char c) { return c >= '0' && c <= '9'; }
static bool is_bare(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || is_digit(c) || c == '_' || c == '-';
}

template <class T> using Result = core::Result<T, Error>;

class Parser {
    using Origin = Value::Origin;

public:
    explicit Parser(Str text) : text_(text) {}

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
    Str text_;
    usize position_ = 0;
    i32 line_ = 1;
    i32 depth_ = 0;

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
    Error error(Str description) const { return {String(description), line_}; }

    // Spaces and a comment, up to the end of the line.
    void skip_spaces() {
        while (peek() == ' ' || peek() == '\t' || (peek() == '\r' && peek(1) == '\n'))
            position_++;
        if (peek() == '#')
            while (!at_end() && peek() != '\n')
                position_++;
    }

    void skip_lines() {
        for (skip_spaces(); peek() == '\n'; skip_spaces()) {
            position_++;
            line_++;
        }
    }

    // [a.b] or [[a.b]]. Returns the table that the following lines belong to.
    Result<Value*> header(Value& root) {
        accept('[');
        bool is_array = accept('[');
        Value* table = &root;
        for (bool last = false; !last;) {
            skip_spaces();
            auto name = key();
            if (!name)
                return core::move(name).error();
            skip_spaces();
            last = !accept('.');
            auto found = table->find(*name);
            if (!found) {
                Value created{.line = line_, .key = name->clone(), .origin = Origin::implicit};
                if (last && is_array) {
                    created.kind = Kind::array;
                    created.origin = Origin::list;
                }
                found = table->members.push(core::move(created));
            }
            Value& next = *found;
            Origin allowed = !last ? next.origin : is_array ? Origin::list : Origin::implicit;
            if (next.origin != allowed || next.origin == Origin::value)
                return error(fmt::format("'{}' is already defined", *name));
            if (last && is_array)
                next.items.push({.line = line_, .origin = Origin::header});
            else if (last)
                next.origin = Origin::header;
            table = next.kind == Kind::array ? &*next.items.last() : &next;
        }
        if (!accept(']') || (is_array && !accept(']')))
            return error("expected ']' after the name of the table");
        return table;
    }

    Result<String> key() {
        if (peek() == '"' || peek() == '\'')
            return string();
        usize start = position_;
        while (is_bare(peek()))
            position_++;
        if (position_ == start)
            return error("expected a name");
        return String(text_.slice(start, position_));
    }

    // key = value
    Result<void> member(Value& table) {
        auto name = key();
        if (!name)
            return core::move(name).error();
        skip_spaces();
        if (peek() == '.')
            return error("names with dots are not supported here; use a [table]");
        if (!accept('='))
            return error(fmt::format("expected '=' after '{}'", *name));
        if (table.find(*name))
            return error(fmt::format("'{}' is already defined", *name));
        skip_spaces();
        auto v = value();
        if (!v)
            return core::move(v).error();
        v->key = *core::move(name);
        table.members.push(*core::move(v));
        return {};
    }

    Result<Value> value() {
        Value result{.line = line_};
        char c = peek();
        if (c == '"' || c == '\'') {
            auto s = string();
            if (!s)
                return core::move(s).error();
            result.kind = Kind::string;
            result.string = *core::move(s);
            return result;
        }
        if (c == '[' || c == '{') {
            if (++depth_ > 32)
                return error("too many nested values");
            auto r = c == '[' ? array() : inline_table();
            depth_--;
            return r;
        }
        usize start = position_;
        while (is_bare(peek()) || peek() == '+' || peek() == '.' || peek() == ':')
            position_++;
        Str word = text_.slice(start, position_);
        if (word == "true" || word == "false") {
            result.kind = Kind::boolean;
            result.boolean = word == "true";
            return result;
        }
        if (word.is_empty())
            return error("expected a value");
        Str digits = text::strip_prefix(word, "-").value_or(text::strip_prefix(word, "+").value_or(word));
        auto number = text::parse<i64>(word);
        // TOML does not allow zeros in front.
        if (!number || (digits.size() > 1 && digits[0] == '0'))
            return error(fmt::format("unsupported value '{}'", word));
        result.kind = Kind::integer;
        result.integer = *number;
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
        skip_spaces();
        if (accept('}'))
            return result;
        for (;;) {
            skip_spaces();
            if (auto r = member(result); !r)
                return core::move(r).error();
            skip_spaces();
            if (accept('}'))
                return result;
            if (!accept(','))
                return error("expected ',' or '}' in the table");
        }
    }

    // The character after "\u" or "\U". Nothing if it is wrong.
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

    Result<String> string() {
        char end = peek();
        if (peek(1) == end && peek(2) == end)
            return error("strings of several lines are not supported");
        position_++;
        String result;
        for (;;) {
            // Everything up to the next character with a meaning is copied at once.
            usize start = position_;
            while (!at_end() && peek() != end && (peek() != '\\' || end == '\'') &&
                   (static_cast<u8>(peek()) >= 0x20 || peek() == '\t') && peek() != 0x7f)
                position_++;
            result.append(text_.slice(start, position_));
            if (at_end() || peek() == '\n')
                return error("the string has no closing quote");
            if (accept(end))
                return result;
            if (!accept('\\'))
                return error("control character in the string");
            char escape = peek();
            position_++;
            switch (escape) {
            case 'n': result.push('\n'); break;
            case 't': result.push('\t'); break;
            case 'r': result.push('\r'); break;
            case 'b': result.push('\b'); break;
            case 'f': result.push('\f'); break;
            case '"': result.push('"'); break;
            case '\\': result.push('\\'); break;
            case 'u':
            case 'U': {
                auto c = character(escape == 'u' ? 4 : 8);
                if (!c)
                    return error("wrong character code in the string");
                result.push(*c);
                break;
            }
            default: return error("unknown escape in the string");
            }
        }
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
