// Nothing here is exported. A pattern as a program for the two machines that search.
export module regex:program;

import core;
import collections;
import text;
import :error;
import :syntax;

// Steps lead from one to the next, and are in several places at the same time: a nondeterministic
// automaton. It works with bytes, so characters that are not ASCII need several steps.
struct Step {
    enum class Kind : u8 {
        bytes,  // goes on by the ranges from `next` to `next + other`, and uses a byte
        split,  // goes on at `next`, and at `other` if that fails
        look,   // goes on at `next` if `other` is true here
        save,   // stores the place in the slot `other`
        match,  // the end
    };
    Kind kind;
    u32 next = 0, other = 0;
};

struct ByteRange {
    u8 low, high;
    u32 next;
};

struct Program {
    Vec<Step> steps;
    Vec<ByteRange> ranges;
    u32 start = 0;       // for a match that begins here
    u32 searching = 0;   // for one that begins here or later
    u32 slot_count = 0;  // two for each group
    u8 looks = 0;        // all that are used
    // Bytes that no step distinguishes have the same class.
    u8 classes[256] = {};
    u32 class_count = 0;
};

// A reversed program reads backwards, and has no groups. Fails if there are more steps than the
// limit.
regex::Result<Program> compile_program(const Syntax& syntax, bool is_reversed, usize limit);

// What is known without the program.
struct Facts {
    String prefix{};           // each match begins with this
    bool is_literal = true;    // and contains nothing else
    bool is_anchored = false;  // each match begins at the start of the text
};
Facts find_facts(const Syntax& syntax);

inline bool is_word_byte(u8 c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}
