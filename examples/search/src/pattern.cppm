// Regular expressions whose time grows only linearly with the text.
//
//     .  [a-z]  [^a-z]  ^  $  \d \w \s \b  ( )  |  *  +  ?
export module search:pattern;

import core;
import collections;
import text;

using collections::Vec;
using core::Option;
using core::Str;
using core::u32;
using core::u8;
using core::usize;
using text::String;

export namespace search {

struct PatternError {
    usize position;
    Str reason;
    Str message() const { return reason; }
};

struct Match {
    usize start, end;
};

class Pattern {
public:
    struct Options {
        bool ignore_case = false;
        bool is_literal = false;
        bool whole_words = false;
    };
    static core::Result<Pattern, PatternError> compile(Str source, Options options);

    // The first match at or after `from`. Among those that start at the same place, the one that
    // the operators prefer: as long as possible.
    Option<Match> find(Str line, usize from = 0) const;

private:
    friend class Compiler;
    friend class Machine;

    enum class Kind : u8 { character, any, set, start, end, word_edge, split, jump, match };
    struct Step {
        Kind kind;
        char32_t character = 0;
        u32 first = 0, second = 0;  // where to go on, or the number of the set
    };
    struct Range {
        char32_t low, high;
    };
    struct Set {
        Vec<Range> ranges{};
        bool is_negated = false;
    };

    Vec<Step> steps_{};
    Vec<Set> sets_{};
    bool ignore_case_ = false;
};

}  // namespace search
