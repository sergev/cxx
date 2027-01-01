#include "json.hpp"

#include "text.hpp"

namespace json {

const Value* Value::find(std::string_view key) const {
    for (const auto& member : members)
        if (member.key == key)
            return &member;
    return nullptr;
}

namespace {

class Parser {
public:
    explicit Parser(std::string_view text) : text_(text) {}

    Result<Value> document() {
        auto result = value();
        skip_spaces();
        if (result && pos_ != text_.size())
            return error("extra text at the end");
        return result;
    }

private:
    std::string_view text_;
    std::size_t pos_ = 0;
    int depth_ = 0;

    char peek() const { return pos_ < text_.size() ? text_[pos_] : '\0'; }
    bool accept(char c) {
        skip_spaces();
        if (pos_ >= text_.size() || text_[pos_] != c)
            return false;
        pos_++;
        return true;
    }
    void skip_spaces() {
        while (peek() == ' ' || peek() == '\n' || peek() == '\r' || peek() == '\t')
            pos_++;
    }
    Error error(const std::string& message) const {
        return {"wrong JSON at offset " + std::to_string(pos_) + ": " + message};
    }

    Result<Value> value() {
        skip_spaces();
        if (peek() == '"') {
            auto s = string();
            if (!s)
                return s.error();
            return Value{.kind = Kind::string, .string = *s};
        }
        if (peek() == '{' || peek() == '[') {
            if (++depth_ > 64)
                return error("too many nested values");
            auto r = peek() == '{' ? object() : array();
            depth_--;
            return r;
        }
        std::size_t start = pos_;
        for (char c = peek(); (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' ||
                              c == '+' || c == '.' || c == 'E';
             c = peek())
            pos_++;
        std::string word(text_.substr(start, pos_ - start));
        if (word == "null")
            return Value{};
        if (word == "true" || word == "false")
            return Value{.kind = Kind::boolean, .boolean = word == "true"};
        if (!word.empty() && (word[0] == '-' || (word[0] >= '0' && word[0] <= '9')))
            return Value{.kind = Kind::number, .string = word};
        return error("expected a value");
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
            result.items.push_back(*item);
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
                return key.error();
            if (!accept(':'))
                return error("expected ':'");
            auto item = value();
            if (!item)
                return item;
            item->key = *key;
            result.members.push_back(*item);
            if (accept('}'))
                return result;
            if (!accept(','))
                return error("expected ',' or '}'");
        }
    }

    Result<std::string> string() {
        std::string result;
        pos_++;
        for (;;) {
            if (pos_ >= text_.size())
                return error("the string has no closing quote");
            char c = text_[pos_++];
            if (c == '"')
                return result;
            if (c != '\\') {
                result += c;
                continue;
            }
            char escape = peek();
            pos_++;
            switch (escape) {
            case '"': case '\\': case '/': result += escape; break;
            case 'n': result += '\n'; break;
            case 't': result += '\t'; break;
            case 'r': result += '\r'; break;
            case 'b': result += '\b'; break;
            case 'f': result += '\f'; break;
            case 'u': {
                long code = hex4();
                // A character above U+FFFF is written as two codes.
                if (code >= 0xd800 && code < 0xdc00 && text_.substr(pos_, 2) == "\\u") {
                    pos_ += 2;
                    long low = hex4();
                    code = low >= 0xdc00 && low < 0xe000
                               ? 0x10000 + (code - 0xd800) * 0x400 + (low - 0xdc00)
                               : -1;
                }
                if (code < 0 || (code >= 0xd800 && code < 0xe000))
                    return error("wrong character code in the string");
                append_utf8(result, code);
                break;
            }
            default: return error("unknown escape in the string");
            }
        }
    }

    long hex4() {
        long code = pos_ <= text_.size() ? parse_hex(text_.substr(pos_), 4) : -1;
        pos_ += 4;
        return code;
    }
};

}  // namespace

Result<Value> parse(std::string_view text) {
    return Parser(text).document();
}

}  // namespace json
