// Searching, splitting and trimming. Nothing here copies text: the results are views into the
// argument.
export module text:search;

import core;
import :utf8;

export namespace text {

using core::Option;

// The position of the first or the last place where `part` occurs.
Option<usize> position_of(Str text, Str part);
Option<usize> last_position_of(Str text, Str part);

inline bool contains(Str text, Str part) { return bool(position_of(text, part)); }
inline bool starts_with(Str text, Str prefix) {
    return text.size() >= prefix.size() && text.slice(0, prefix.size()) == prefix;
}
inline bool ends_with(Str text, Str suffix) {
    return text.size() >= suffix.size() && text.slice_from(text.size() - suffix.size()) == suffix;
}

// The rest of the text, if it starts or ends with the given part.
Option<Str> strip_prefix(Str text, Str prefix);
Option<Str> strip_suffix(Str text, Str suffix);

// Whether the texts are the same if small and capital letters of ASCII count as equal.
bool is_same_ignoring_ascii_case(Str a, Str b);

// Removes spaces, tabs and line ends.
Str trim(Str text);
Str trim_start(Str text);
Str trim_end(Str text);

struct Halves {
    Str before, after;
};
// Splits at the first separator.
Option<Halves> split_once(Str text, Str separator);

// The parts of a text, for use in a range-for.
class Split {
public:
    class Iterator {
    public:
        Str operator*() const { return part_; }
        Iterator& operator++() {
            advance();
            return *this;
        }
        friend bool operator==(const Iterator& a, const Iterator& b) {
            return a.at_end_ == b.at_end_;  // only used to compare with end()
        }

    private:
        friend class Split;
        void advance();
        Str part_, separator_;
        Option<Str> rest_;
        bool lines_ = false;
        bool at_end_ = true;
    };

    Iterator begin() const;
    Iterator end() const { return Iterator(); }

private:
    friend Split split(Str text, Str separator, core::Location at);
    friend Split lines(Str text);
    Str text_, separator_;
    bool lines_ = false;
};

// "a,,b" split at "," gives "a", "" and "b". An empty text gives one empty part. Panics if the
// separator is empty.
Split split(Str text, Str separator, core::Location at = core::Location::here());

// The lines without their ends, "\n" or "\r\n". There is no empty line after the last "\n".
Split lines(Str text);

}  // namespace text
