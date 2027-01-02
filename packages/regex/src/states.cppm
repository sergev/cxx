// Nothing here is exported. The fast machine, which finds where a match begins and ends.
//
// It follows all steps of a program at once. Each set of steps where it can be is a state, and it
// remembers which state follows for each byte: a deterministic automaton, built when it is needed.
// Then a byte costs only a look into a table.
export module regex:states;

import core;
import collections;
import :program;

using core::Option;

// Numbers of steps, in the order in which they were added.
class StepSet {
public:
    explicit StepSet(usize size)
        : members_(Vec<u32>::filled(size, 0)), places_(Vec<u32>::filled(size, 0)) {}
    bool contains(u32 step) const {
        const u32 place = places_.data()[step];
        return place < size_ && members_.data()[place] == step;
    }
    // Returns false if it is there already.
    bool insert(u32 step) {
        if (contains(step))
            return false;
        places_.data()[step] = size_;
        members_.data()[size_++] = step;
        return true;
    }
    void clear() { size_ = 0; }
    bool is_empty() const { return size_ == 0; }
    const u32* begin() const { return members_.data(); }
    const u32* end() const { return members_.data() + size_; }

private:
    Vec<u32> members_, places_;
    u32 size_ = 0;
};

class StateMachine {
public:
    enum class Status : u8 { missing, found, gave_up };
    struct Outcome {
        Status status;
        usize position = 0;
    };

    // With `is_longest`, looks for the longest match, and otherwise for the preferred one. Uses
    // about `memory` bytes. `prefix` is what each match begins with.
    StateMachine(const Program& program, bool is_longest, usize memory, Str prefix);

    // Where the first match ends that begins at `from`, or also later. With `is_first_enough`, only
    // whether there is one.
    Outcome find_end(Str text, usize from, bool is_anchored, bool is_first_enough);
    // For a reversed program: where the match that ends at `end` begins, at `from` or later.
    Outcome find_start(Str text, usize from, usize end);

private:
    // A state, as the place of its row in the table, and what is special about it.
    using State = u32;
    static constexpr State is_start = 1u << 28, is_match = 1u << 29, is_dead = 1u << 30,
                           is_unknown = 1u << 31, place = is_start - 1;
    static constexpr State gave_up = is_unknown | is_dead;
    enum class Before : u8 { text_start, new_line, word, other };

    struct Row {
        u32 first, count;  // its steps
        u8 flags;          // from `Flag`
        u8 known;          // conditions that are true at its place, whatever follows
        State tags;
    };
    enum Flag : u8 { matches = 1, after_word = 2 };

    State start_state(Before before, bool is_anchored);
    State next_state(State state, u32 byte_class, usize position);
    State add_state(u8 flags, u8 known, State tags);
    void follow(StepSet& set, u32 step, u8 known);
    void add_step(StepSet& set, u32 step);
    usize find_bucket(const Row& wanted) const;
    void clear();
    static Before before(Str text, usize position);

    const Program& program_;
    bool is_longest_;
    usize memory_;
    Str prefix_;
    u32 width_;              // of a row: the classes, and one more for the end of the text
    u8 examples_[256] = {};  // a byte of each class

    Vec<State> table_;
    Vec<Row> rows_;
    Vec<u32> steps_;    // of all rows
    Vec<u32> buckets_;  // finds rows by their contents; 0 is an empty place
    State starts_[2][4];
    StepSet current_, next_;
    Vec<u32> stack_;
    usize cleared_at_ = 0;
};
