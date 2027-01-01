// Characters in UTF-8.
export module text:utf8;

import core;

export namespace text {

using core::Str;
using core::usize;

// Stands for bytes that are not valid UTF-8.
inline constexpr char32_t replacement_character = 0xfffd;

// A character and the number of bytes it takes in the text.
struct Decoded {
    char32_t character;
    usize size;
    bool is_valid;
};

// Decodes the character at the start of the text, which must not be empty. An invalid byte
// gives the replacement character and the size 1.
Decoded decode(Str text, core::Location at = core::Location::here());

// The position of the first invalid byte, or nothing if the bytes are valid UTF-8.
core::Option<usize> position_of_invalid(core::Span<const core::u8> bytes);

// The bytes as text, without copying them. Nothing if they are not valid UTF-8.
core::Option<Str> as_utf8(core::Span<const core::u8> bytes);

// The characters of a text, for use in a range-for:
//
//     for (char32_t c : text::characters("naïve")) ...
class Characters {
public:
    class Iterator {
    public:
        explicit Iterator(Str rest) : rest_(rest) { advance(); }
        char32_t operator*() const { return current_.character; }
        Iterator& operator++() {
            rest_ = rest_.slice_from(current_.size);
            advance();
            return *this;
        }
        friend bool operator==(const Iterator& a, const Iterator& b) {
            return a.rest_.size() == b.rest_.size();
        }

    private:
        void advance() {
            if (!rest_.is_empty())
                current_ = decode(rest_);
        }
        Str rest_;
        Decoded current_{};
    };

    explicit Characters(Str text) : text_(text) {}
    Iterator begin() const { return Iterator(text_); }
    Iterator end() const { return Iterator(Str()); }

private:
    Str text_;
};

inline Characters characters(Str text) { return Characters(text); }

// The number of characters. Takes time in proportion to the size.
usize count_characters(Str text);

}  // namespace text
