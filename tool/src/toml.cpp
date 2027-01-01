#include "toml.hpp"

namespace toml {

const Value* Value::find(std::string_view key) const {
    for (const auto& member : members)
        if (member.key == key)
            return &member.value;
    return nullptr;
}

const char* name(Kind kind) {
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

static void append_utf8(std::string& out, unsigned long c) {
    if (c < 0x80) {
        out += char(c);
    } else if (c < 0x800) {
        out += char(0xc0 | c >> 6);
        out += char(0x80 | (c & 63));
    } else if (c < 0x10000) {
        out += char(0xe0 | c >> 12);
        out += char(0x80 | (c >> 6 & 63));
        out += char(0x80 | (c & 63));
    } else {
        out += char(0xf0 | c >> 18);
        out += char(0x80 | (c >> 12 & 63));
        out += char(0x80 | (c >> 6 & 63));
        out += char(0x80 | (c & 63));
    }
}

class Parser {
    using Origin = Value::Origin;

public:
    Parser(std::string_view text, const std::string& file) : text_(text), file_(file) {}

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
                    return r.error();
                table = *r;
            } else if (auto r = member(*table); !r) {
                return r.error();
            }
            skip_spaces();
            if (!at_end() && peek() != '\n')
                return error("expected the end of the line");
        }
    }

private:
    std::string_view text_;
    const std::string& file_;
    std::size_t pos_ = 0;
    int line_ = 1;
    int depth_ = 0;

    bool at_end() const { return pos_ >= text_.size(); }
    char peek() const { return at_end() ? '\0' : text_[pos_]; }
    bool accept(char c) {
        if (at_end() || peek() != c)
            return false;
        pos_++;
        return true;
    }
    Error error(const std::string& message) const { return {message, file_, line_}; }

    // Spaces and a comment, up to the end of the line.
    void skip_spaces() {
        while (peek() == ' ' || peek() == '\t' || (peek() == '\r' && text_.substr(pos_, 2) == "\r\n"))
            pos_++;
        if (peek() == '#')
            while (!at_end() && peek() != '\n')
                pos_++;
    }

    void skip_lines() {
        for (skip_spaces(); peek() == '\n'; skip_spaces()) {
            pos_++;
            line_++;
        }
    }

    // [a.b] or [[a.b]]. Returns the table that the following lines belong to.
    Result<Value*> header(Value& root) {
        accept('[');
        bool is_array = accept('[');
        int line = line_;
        Value* table = &root;
        for (;;) {
            skip_spaces();
            auto k = key();
            if (!k)
                return k.error();
            skip_spaces();
            bool last = !accept('.');
            Value* next = const_cast<Value*>(table->find(*k));
            if (!next) {
                table->members.push_back({*k, line, {.line = line, .origin = Origin::implicit}});
                next = &table->members.back().value;
                if (last && is_array) {
                    next->kind = Kind::array;
                    next->origin = Origin::list;
                }
            }
            Origin allowed = !last ? next->origin : is_array ? Origin::list : Origin::implicit;
            if (next->origin != allowed || next->origin == Origin::value)
                return error("'" + *k + "' is already defined");
            if (last && is_array)
                next->items.push_back({.line = line, .origin = Origin::header});
            else if (last)
                next->origin = Origin::header;
            if (next->kind == Kind::array)
                next = &next->items.back();
            table = next;
            if (last)
                break;
        }
        if (!accept(']') || (is_array && !accept(']')))
            return error("expected ']' after the name of the table");
        return table;
    }

    Result<std::string> key() {
        if (peek() == '"' || peek() == '\'')
            return string();
        std::size_t start = pos_;
        while (is_bare(peek()))
            pos_++;
        if (pos_ == start)
            return error("expected a name");
        return std::string(text_.substr(start, pos_ - start));
    }

    // key = value
    Result<void> member(Value& table) {
        int line = line_;
        auto k = key();
        if (!k)
            return k.error();
        skip_spaces();
        if (peek() == '.')
            return error("names with dots are not supported here; use a [table]");
        if (!accept('='))
            return error("expected '=' after '" + *k + "'");
        if (table.find(*k))
            return error("'" + *k + "' is already defined");
        skip_spaces();
        auto v = value();
        if (!v)
            return v.error();
        table.members.push_back({*k, line, *v});
        return {};
    }

    Result<Value> value() {
        Value result{.line = line_};
        char c = peek();
        if (c == '"' || c == '\'') {
            auto s = string();
            if (!s)
                return s.error();
            result.kind = Kind::string;
            result.string = *s;
            return result;
        }
        if (c == '[' || c == '{') {
            if (++depth_ > 32)
                return error("too many nested values");
            auto r = c == '[' ? array() : inline_table();
            depth_--;
            return r;
        }
        std::size_t start = pos_;
        while (is_bare(peek()) || peek() == '+' || peek() == '.' || peek() == ':')
            pos_++;
        std::string_view word = text_.substr(start, pos_ - start);
        if (word == "true" || word == "false") {
            result.kind = Kind::boolean;
            result.boolean = word == "true";
            return result;
        }
        if (word.empty())
            return error("expected a value");
        result.kind = Kind::integer;
        std::string_view digits = word;
        bool negative = digits.starts_with('-');
        if (negative || digits.starts_with('+'))
            digits.remove_prefix(1);
        if (digits.empty() || digits.size() > 18 || (digits.size() > 1 && digits[0] == '0'))
            return error("unsupported value '" + std::string(word) + "'");
        for (char d : digits) {
            if (!is_digit(d))
                return error("unsupported value '" + std::string(word) + "'");
            result.integer = result.integer * 10 + (d - '0');
        }
        if (negative)
            result.integer = -result.integer;
        return result;
    }

    Result<Value> array() {
        Value result{.kind = Kind::array, .line = line_};
        accept('[');
        for (;;) {
            skip_lines();
            if (accept(']'))
                return result;
            auto v = value();
            if (!v)
                return v;
            result.items.push_back(*v);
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
                return r.error();
            skip_spaces();
            if (accept('}'))
                return result;
            if (!accept(','))
                return error("expected ',' or '}' in the table");
        }
    }

    Result<std::string> string() {
        char end = peek();
        if (text_.substr(pos_, 3) == std::string(3, end))
            return error("strings of several lines are not supported");
        pos_++;
        std::string result;
        for (;;) {
            if (at_end() || peek() == '\n')
                return error("the string has no closing quote");
            char c = text_[pos_++];
            if (c == end)
                return result;
            if ((static_cast<unsigned char>(c) < 0x20 && c != '\t') || c == 0x7f)
                return error("control character in the string");
            if (c != '\\' || end == '\'') {
                result += c;
                continue;
            }
            char escape = peek();
            pos_++;
            switch (escape) {
            case 'n': result += '\n'; break;
            case 't': result += '\t'; break;
            case 'r': result += '\r'; break;
            case 'b': result += '\b'; break;
            case 'f': result += '\f'; break;
            case '"': result += '"'; break;
            case '\\': result += '\\'; break;
            case 'u':
            case 'U': {
                unsigned long code = 0;
                for (int i = 0; i < (escape == 'u' ? 4 : 8); i++) {
                    char h = peek();
                    int digit = is_digit(h)              ? h - '0'
                                : h >= 'a' && h <= 'f' ? h - 'a' + 10
                                : h >= 'A' && h <= 'F' ? h - 'A' + 10
                                                       : -1;
                    if (digit < 0)
                        return error("wrong character code in the string");
                    code = code * 16 + digit;
                    pos_++;
                }
                if (code > 0x10ffff || (code >= 0xd800 && code < 0xe000))
                    return error("wrong character code in the string");
                append_utf8(result, code);
                break;
            }
            default: return error("unknown escape in the string");
            }
        }
    }
};

Result<Value> parse(std::string_view text, const std::string& file) {
    return Parser(text, file).document();
}

std::string quote(std::string_view text) {
    std::string result = "\"";
    for (char c : text) {
        if (c == '"' || c == '\\')
            (result += '\\') += c;
        else if (c == '\n')
            result += "\\n";
        else if (c == '\t')
            result += "\\t";
        else if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f) {
            const char* hex = "0123456789abcdef";
            result += "\\u00";
            result += hex[c >> 4 & 15];
            result += hex[c & 15];
        } else
            result += c;
    }
    return result + "\"";
}

}  // namespace toml
