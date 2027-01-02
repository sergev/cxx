// Nothing here is exported. Reading patterns.
export module regex:syntax;

import core;
import collections;
import text;
import :error;

using collections::Vec;
using core::Str, core::u32, core::u8, core::usize;
using text::String;

// Conditions for a place in the text. They are bits, so that one number can hold several.
namespace look {
inline constexpr u8 text_start = 1, text_end = 2, line_start = 4, line_end = 8, word_edge = 16,
                    no_word_edge = 32;
inline constexpr u8 lines = line_start | line_end, words = word_edge | no_word_edge;
}  // namespace look

struct CharacterRange {
    char32_t low, high;
};

struct Node {
    enum class Kind : u8 { empty, character, set, look, sequence, alternatives, repeat, group };
    static constexpr u32 unlimited = core::max_of<u32>;

    Kind kind = Kind::empty;
    bool can_be_empty = true;   // whether it can match without using a character
    bool is_lazy = false;       // repeat: as few as possible
    u8 look = 0;
    char32_t character = 0;
    u32 first = 0, count = 0;   // set: in `ranges`. Otherwise, the children in `children`
    u32 least = 0, most = 0;    // repeat
    u32 group = 0;              // its number
};

struct Syntax {
    Vec<Node> nodes;
    Vec<u32> children;            // numbers of nodes
    Vec<CharacterRange> ranges;   // those of one set are in order, and do not touch
    Vec<String> names;            // for each group from 0; "" if it has none
    u32 root = 0;
};

struct SyntaxOptions {
    bool ignore_case, multi_line, dot_matches_newline;
};

regex::Result<Syntax> parse_pattern(Str pattern, SyntaxOptions options);
