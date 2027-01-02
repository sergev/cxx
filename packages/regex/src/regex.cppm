// Searching with a pattern.
export module regex:regex;

import core;
import collections;
import sync;
import text;
import :error;

struct Compiled;

export namespace regex {

using core::Location, core::Option;
using collections::Vec;
using text::String;

struct Options {
    bool ignore_case = false;          // for the letters of ASCII; also (?i) in the pattern
    bool multi_line = false;           // ^ and $ also match at the start and end of lines; (?m)
    bool dot_matches_newline = false;  // (?s)
    // The pattern is an error if it needs more steps. A large one with {1000} needs more time and
    // memory. This is for patterns from strangers.
    usize size_limit = 50'000;
    // For each thread that searches at the same time. With less, some patterns are slower.
    usize memory_limit = 4 << 20;
};

// Where something was found. The text is a part of the one that was searched.
struct Match {
    usize position = 0;  // in bytes
    core::Str text{};
    constexpr usize end() const { return position + text.size(); }
};

// A match with its groups.
class Captures {
public:
    Captures(Captures&& other);
    Captures& operator=(Captures&& other);
    ~Captures();

    // The number of groups, with 0 for the whole match.
    usize size() const { return groups_.size(); }
    // What a group has matched. If it is repeated, the last time. Nothing if it was not used.
    // Panics if there is no such group.
    Option<Match> operator[](usize group, Location at = Location::here()) const;
    Option<Match> operator[](core::Str name, Location at = Location::here()) const;

private:
    friend class Regex;
    Captures(Vec<Option<Match>> groups, const sync::Arc<Compiled>& compiled);
    Vec<Option<Match>> groups_;
    sync::Arc<Compiled> compiled_;
};

class Matches;

// A pattern that is ready for searching. Different threads can use the same one at the same time.
//
// One search takes time in proportion to the size of the text, whatever the pattern is, and never
// more than the size of the text times the size of the pattern.
//
// A search finds the match that begins first. If several begin there, it prefers the first
// alternative of a|b, and as many as possible for * and as few as possible for *?, like Perl and
// most other languages.
//
// The text should be UTF-8. Bytes that are not valid match nothing.
class Regex {
public:
    static Result<Regex> compile(core::Str pattern, const Options& options = {});
    Regex(Regex&& other);
    Regex& operator=(Regex&& other);
    ~Regex();
    // Shares everything with the original.
    Regex clone() const;

    core::Str pattern() const;

    // Whether there is a match anywhere. Faster than `find`.
    bool is_match(core::Str text) const;
    // The first match that begins at `from` or later. What is before `from` still counts for ^ and
    // \b. Panics if `from` is after the end.
    Option<Match> find(core::Str text, usize from = 0, Location at = Location::here()) const;
    // The same with the groups, which takes longer.
    Option<Captures> captures(core::Str text, usize from = 0, Location at = Location::here()) const;
    // All matches from left to right, which do not overlap. For use in a range-for. The Regex and
    // the text must live longer.
    Matches find_all(core::Str text) const;

    // The parts of the text between the matches.
    Vec<core::Str> split(core::Str text) const;
    // The text with something else for each match. In `replacement`, $1 and ${1} stand for a group,
    // $0 for the whole match, ${name} for a group with a name, and $$ for a $. Panics if there is
    // no such group, or if a $ is followed by something else.
    String replace_all(core::Str text, core::Str replacement, Location at = Location::here()) const;
    String replace_first(core::Str text, core::Str replacement,
                         Location at = Location::here()) const;
    // The same with a function, whose results are not changed any more.
    String replace_all(core::Str text, core::FunctionRef<String(const Captures&)> function) const;

    // The number of groups, with 0 for the whole match.
    usize group_count() const;
    // The name of a group, or "". Panics if there is no such group.
    core::Str group_name(usize group, Location at = Location::here()) const;

private:
    explicit Regex(const sync::Arc<Compiled>& compiled);
    String replace(core::Str text, core::Str replacement, bool is_once, Location at) const;
    sync::Arc<Compiled> compiled_;
};

// See `Regex::find_all`. After a match, the next one begins at its end or later. An empty match at
// the end of the one before is left out.
class Matches {
public:
    class Iterator {
    public:
        const Match& operator*() const { return *match_; }
        const Match* operator->() const { return &*match_; }
        Iterator& operator++() {
            advance();
            return *this;
        }
        friend bool operator==(const Iterator& a, const Iterator& b) {
            return bool(a.match_) == bool(b.match_);  // only used to compare with end()
        }

    private:
        friend class Matches;
        void advance();
        const Regex* regex_ = nullptr;
        core::Str text_{};
        Option<Match> match_{};
    };
    Iterator begin() const;
    Iterator end() const { return Iterator(); }

private:
    friend class Regex;
    Matches(const Regex& regex, core::Str text) : regex_(&regex), text_(text) {}
    const Regex* regex_;
    core::Str text_;
};

inline Matches Regex::find_all(core::Str text) const { return Matches(*this, text); }

// A pattern that matches exactly this text.
String escape(core::Str text);

}  // namespace regex
