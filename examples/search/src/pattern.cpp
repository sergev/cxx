module search;

import core;
import algo;
import collections;
import text;

namespace search {

static char32_t lower(char32_t c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static bool is_word(char32_t c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
           c >= 0x80;
}

// Translates a pattern into steps. Each function appends the steps for one part of the grammar.
class Compiler {
public:
    Compiler(Str source, Pattern& out) : rest_(source), size_(source.size()), out_(out) {}

    Option<PatternError> compile(Pattern::Options options) {
        if (options.whole_words)
            add({Kind::word_edge});
        if (options.is_literal) {
            for (char32_t c : text::characters(rest_))
                add_character(c);
        } else {
            alternatives();
            if (!error_ && !rest_.is_empty())
                fail("there is no '(' for this ')'");
        }
        if (options.whole_words)
            add({Kind::word_edge});
        add({Kind::match});
        return error_;
    }

private:
    using Kind = Pattern::Kind;
    using Step = Pattern::Step;

    u32 here() const { return static_cast<u32>(out_.steps_.size()); }
    void add(Step step) { out_.steps_.push(step); }
    void add_character(char32_t c) {
        add({.kind = Kind::character, .character = out_.ignore_case_ ? lower(c) : c});
    }
    void fail(Str reason) {
        if (!error_)
            error_ = PatternError{size_ - rest_.size(), reason};
    }
    char32_t peek() const { return rest_.is_empty() ? U'\0' : text::decode(rest_).character; }
    char32_t next() {
        auto decoded = text::decode(rest_);
        rest_ = rest_.slice_from(decoded.size);
        return decoded.character;
    }
    bool skip(char32_t c) {
        if (rest_.is_empty() || peek() != c)
            return false;
        next();
        return true;
    }

    // Makes room for a step before those from `at` on, and corrects their targets.
    void insert(u32 at, Step step) {
        for (Step& s : out_.steps_.slice(at, out_.steps_.size())) {
            if (s.kind == Kind::split || s.kind == Kind::jump)
                s.first++;
            if (s.kind == Kind::split)
                s.second++;
        }
        out_.steps_.insert(at, step);
    }

    void alternatives() {
        if (++depth_ > 200)
            return fail("there are too many brackets inside each other");
        u32 start = here();
        sequence();
        if (skip('|')) {
            // split first, second; first...; jump end; second...
            insert(start, {.kind = Kind::split, .first = start + 1, .second = here() + 2});
            u32 jump = here();
            add({.kind = Kind::jump});
            alternatives();
            out_.steps_[jump].first = here();
        }
        depth_--;
    }

    void sequence() {
        while (!error_ && !rest_.is_empty() && peek() != '|' && peek() != ')')
            repeated();
    }

    void repeated() {
        u32 start = here();
        atom();
        while (!error_) {
            if (skip('*')) {
                insert(start, {.kind = Kind::split, .first = start + 1, .second = here() + 2});
                add({.kind = Kind::jump, .first = start});
            } else if (skip('+')) {
                add({.kind = Kind::split, .first = start, .second = here() + 1});
            } else if (skip('?')) {
                insert(start, {.kind = Kind::split, .first = start + 1, .second = here() + 1});
            } else {
                return;
            }
        }
    }

    void atom() {
        char32_t c = peek();
        if (c == '*' || c == '+' || c == '?')
            return fail("there is nothing to repeat");
        next();
        switch (c) {
        case '.': return add({Kind::any});
        case '^': return add({Kind::start});
        case '$': return add({Kind::end});
        case '[': return set();
        case '(':
            alternatives();
            if (!error_ && !skip(')'))
                fail("a ')' is missing");
            return;
        case '\\': return escape();
        default: return add_character(c);
        }
    }

    void escape() {
        if (rest_.is_empty())
            return fail("something must follow the '\\'");
        char32_t c = next();
        if (c == 'b')
            return add({Kind::word_edge});
        Pattern::Set set;
        if (add_class(set, c))
            return add_set(core::move(set));
        add_character(c == 't' ? U'\t' : c);
    }

    // Adds what \d, \w and \s mean. Returns false for other letters.
    static bool add_class(Pattern::Set& set, char32_t c) {
        switch (c) {
        case 'd': set.ranges.push({'0', '9'}); return true;
        case 's':
            set.ranges.push({' ', ' '});
            set.ranges.push({'\t', '\r'});
            return true;
        case 'w':
            set.ranges.push({'a', 'z'});
            set.ranges.push({'A', 'Z'});
            set.ranges.push({'0', '9'});
            set.ranges.push({'_', '_'});
            return true;
        default: return false;
        }
    }

    void add_set(Pattern::Set set) {
        add({.kind = Kind::set, .first = static_cast<u32>(out_.sets_.size())});
        out_.sets_.push(core::move(set));
    }

    void set() {
        Pattern::Set set;
        set.is_negated = skip('^');
        for (bool is_first = true;; is_first = false) {
            if (rest_.is_empty())
                return fail("a ']' is missing");
            char32_t low = next();
            if (low == ']' && !is_first)
                break;
            if (low == '\\' && !rest_.is_empty()) {
                low = next();
                if (add_class(set, low))
                    continue;
            }
            char32_t high = low;
            if (rest_.size() >= 2 && rest_[0] == '-' && rest_[1] != ']') {
                next();
                high = next();
            }
            if (high < low)
                return fail("the range is the wrong way round");
            set.ranges.push({low, high});
        }
        add_set(core::move(set));
    }

    Str rest_;
    usize size_;
    Pattern& out_;
    int depth_ = 0;
    Option<PatternError> error_;
};

core::Result<Pattern, PatternError> Pattern::compile(Str source, Options options) {
    Pattern result;
    result.ignore_case_ = options.ignore_case;
    if (auto error = Compiler(source, result).compile(options))
        return *error;
    return result;
}

// Follows all possible ways through the steps at the same time, one character after another.
class Machine {
public:
    Machine(const Pattern& pattern, Str line)
        : pattern_(pattern), line_(line), seen_(Vec<usize>::filled(pattern.steps_.size(), 0)) {}

    Option<Match> run(usize position) {
        Option<Match> best;
        Vec<Way> now, later;
        for (;;) {
            round_++;
            // Going on with an older way is better than starting a new one.
            for (Way way : now)
                follow(later, way.step, way.start, position);
            if (!best)
                follow(later, 0, position, position);
            core::swap(now, later);
            later.clear();

            bool at_end = position == line_.size();
            auto decoded = at_end ? text::Decoded{} : text::decode(line_.slice_from(position));
            for (Way way : now) {
                const auto& step = pattern_.steps_[way.step];
                if (step.kind == Pattern::Kind::match) {
                    best = Match{way.start, position};
                    break;  // the ways after this one are worse
                }
                if (!at_end && accepts(step, decoded.character))
                    later.push({way.step + 1, way.start});
            }
            core::swap(now, later);
            later.clear();
            if (at_end || (best && now.is_empty()))
                return best;
            position += decoded.size;
        }
    }

private:
    struct Way {
        u32 step;
        usize start;
    };

    bool accepts(const Pattern::Step& step, char32_t c) const {
        switch (step.kind) {
        case Pattern::Kind::any: return true;
        case Pattern::Kind::character:
            return (pattern_.ignore_case_ ? lower(c) : c) == step.character;
        case Pattern::Kind::set: {
            const auto& set = pattern_.sets_[step.first];
            auto has = [&](char32_t x) {
                return algo::any(set.ranges, [&](auto r) { return x >= r.low && x <= r.high; });
            };
            bool found = has(c);
            if (!found && pattern_.ignore_case_)
                found = has(lower(c)) || (c >= 'a' && c <= 'z' && has(c - 32));
            return found != set.is_negated;
        }
        default: return false;
        }
    }

    // Adds the steps that are reached without a character. Each one only once in each round.
    void follow(Vec<Way>& ways, u32 number, usize start, usize position) {
        if (seen_[number] == round_)
            return;
        seen_[number] = round_;
        const auto& step = pattern_.steps_[number];
        switch (step.kind) {
        case Pattern::Kind::jump: return follow(ways, step.first, start, position);
        case Pattern::Kind::split:
            follow(ways, step.first, start, position);
            return follow(ways, step.second, start, position);
        case Pattern::Kind::start:
            if (position == 0)
                follow(ways, number + 1, start, position);
            return;
        case Pattern::Kind::end:
            if (position == line_.size())
                follow(ways, number + 1, start, position);
            return;
        case Pattern::Kind::word_edge:
            if (is_word_edge(position))
                follow(ways, number + 1, start, position);
            return;
        default: ways.push({number, start});
        }
    }

    bool is_word_edge(usize position) const {
        // One byte is enough, because all bytes of other characters are 0x80 or more.
        auto word_at = [&](usize i) { return is_word(static_cast<u8>(line_[i])); };
        bool before = position > 0 && word_at(position - 1);
        bool after = position < line_.size() && word_at(position);
        return before != after;
    }

    const Pattern& pattern_;
    Str line_;
    Vec<usize> seen_;  // the last round in which each step was added
    usize round_ = 0;
};

Option<Match> Pattern::find(Str line, usize from) const { return Machine(*this, line).run(from); }

}  // namespace search
