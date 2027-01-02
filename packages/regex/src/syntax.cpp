module regex;

import core;
import collections;
import text;

using Kind = Node::Kind;
using regex::Error, regex::Result;

static constexpr u32 deepest = 200;        // groups in groups
static constexpr u32 most_repeats = 1000;  // in {n,m}
static constexpr char32_t last_character = 0x10ffff;

static bool is_digit(char32_t c) { return c >= '0' && c <= '9'; }
static bool is_small(char32_t c) { return c >= 'a' && c <= 'z'; }
static bool is_capital(char32_t c) { return c >= 'A' && c <= 'Z'; }
static bool is_letter(char32_t c) { return is_small(c) || is_capital(c); }

namespace {

using Ranges = Vec<CharacterRange>;

class PatternParser {
public:
    PatternParser(Str pattern, SyntaxOptions options) : pattern_(pattern), options_(options) {}

    Result<Syntax> parse() {
        if (auto wrong = text::position_of_invalid(core::bytes_of(pattern_)))
            return Error{*wrong, "the pattern is not UTF-8"};
        syntax_.names.push({});
        auto root = take_alternatives();
        if (!root)
            return root.error();
        if (!is_at_end())
            return wrong("there is no '(' for this ')'");
        syntax_.root = *root;
        return core::move(syntax_);
    }

private:
    Error wrong(Str message) const { return {position_, message}; }

    bool is_at_end() const { return position_ == pattern_.size(); }
    // The next character, or 0 at the end.
    char32_t peek() const {
        return is_at_end() ? 0 : text::decode(pattern_.slice_from(position_)).character;
    }
    char32_t take() {
        const auto next = text::decode(pattern_.slice_from(position_));
        position_ += next.size;
        return next.character;
    }
    bool take(Str expected) {
        if (!text::starts_with(pattern_.slice_from(position_), expected))
            return false;
        position_ += expected.size();
        return true;
    }

    u32 add(const Node& node) {
        syntax_.nodes.push(node);
        return static_cast<u32>(syntax_.nodes.size() - 1);
    }
    u32 add_parent(Node node, core::Span<const u32> children) {
        node.first = static_cast<u32>(syntax_.children.size());
        node.count = static_cast<u32>(children.size());
        syntax_.children.append(children);
        return add(node);
    }
    u32 add_look(u8 look) { return add({.kind = Kind::look, .look = look}); }

    u32 add_character(char32_t c) {
        if (options_.ignore_case && is_letter(c)) {
            Ranges both{{c & ~char32_t(32), c & ~char32_t(32)}, {c | 32, c | 32}};
            return add_set(both, false);
        }
        return add({.kind = Kind::character, .can_be_empty = false, .character = c});
    }

    // Puts the ranges in order, and joins those that touch.
    u32 add_set(Ranges& ranges, bool is_negated) {
        if (options_.ignore_case)
            for (usize i = 0, size = ranges.size(); i < size; i++) {
                const CharacterRange range = ranges[i];
                auto add_other = [&](char32_t low, char32_t high) {
                    low = core::max(low, range.low);
                    high = core::min(high, range.high);
                    if (low <= high)
                        ranges.push({low ^ 32, high ^ 32});
                };
                add_other('a', 'z');
                add_other('A', 'Z');
            }
        sort(ranges);
        Node node{.kind = Kind::set, .can_be_empty = false,
                  .first = static_cast<u32>(syntax_.ranges.size())};
        char32_t next = 0;  // the first one that is not covered so far
        auto push = [&](char32_t low, char32_t high) {
            if (low <= high)
                syntax_.ranges.push({low, high});
        };
        for (usize i = 0; i < ranges.size();) {
            CharacterRange joined = ranges[i];
            for (i++; i < ranges.size() && ranges[i].low <= joined.high + 1; i++)
                joined.high = core::max(joined.high, ranges[i].high);
            if (!is_negated)
                push(joined.low, joined.high);
            else if (joined.low > 0)
                push(next, joined.low - 1);
            next = joined.high + 1;
        }
        if (is_negated && next <= last_character)
            push(next, last_character);
        node.count = static_cast<u32>(syntax_.ranges.size()) - node.first;
        return add(node);
    }

    // Sets are small, and usually nearly in order.
    static void sort(Ranges& ranges) {
        for (usize width = 1; width < ranges.size(); width *= 2) {
            Ranges merged;
            for (usize start = 0; start < ranges.size(); start += 2 * width) {
                usize a = start, b = core::min(start + width, ranges.size());
                const usize a_end = b, b_end = core::min(start + 2 * width, ranges.size());
                while (a < a_end || b < b_end)
                    merged.push(b == b_end || (a < a_end && ranges[a].low <= ranges[b].low)
                                    ? ranges[a++] : ranges[b++]);
            }
            ranges = core::move(merged);
        }
    }

    Result<u32> take_alternatives() {
        Vec<u32> alternatives;
        bool can_be_empty = false;
        do {
            auto sequence = take_sequence();
            if (!sequence)
                return sequence;
            can_be_empty |= syntax_.nodes[*sequence].can_be_empty;
            alternatives.push(*sequence);
        } while (take("|"));
        if (alternatives.size() == 1)
            return alternatives[0];
        return add_parent({.kind = Kind::alternatives, .can_be_empty = can_be_empty}, alternatives);
    }

    Result<u32> take_sequence() {
        Vec<u32> parts;
        bool can_be_empty = true;
        while (!is_at_end() && peek() != '|' && peek() != ')') {
            auto part = take_repeated();
            if (!part)
                return part;
            if (syntax_.nodes[*part].kind == Kind::empty)
                continue;
            can_be_empty &= syntax_.nodes[*part].can_be_empty;
            parts.push(*part);
        }
        if (parts.is_empty())
            return add({});
        if (parts.size() == 1)
            return parts[0];
        return add_parent({.kind = Kind::sequence, .can_be_empty = can_be_empty}, parts);
    }

    // "{3}", "{3,}" or "{3,5}". Anything else that begins like this is ordinary text.
    bool take_count(u32& least, u32& most) {
        const usize start = position_;
        auto number = [&](u32& value) {
            const usize before = position_;
            for (value = 0; is_digit(peek()); position_++)
                value = core::min(value * 10 + (peek() - '0'), most_repeats + 1);
            return position_ > before;
        };
        if (take("{") && number(least)) {
            most = least;
            if (take(",") && !number(most))
                most = Node::unlimited;
            if (take("}"))
                return true;
        }
        position_ = start;
        return false;
    }

    Result<u32> take_repeated() {
        const usize start = position_;
        u32 least = 0, most = 0;
        auto take_operator = [&] {
            least = 0;
            most = Node::unlimited;
            if (take("*"))
                return true;
            if (take("+")) {
                least = 1;
                return true;
            }
            if (take("?")) {
                most = 1;
                return true;
            }
            return take_count(least, most);
        };
        if (take_operator())
            return Error{start, "there is nothing to repeat"};
        auto part = take_part();
        if (!part)
            return part;
        const usize operator_position = position_;
        if (!take_operator())
            return part;
        if (least > most_repeats || (most > most_repeats && most != Node::unlimited))
            return Error{operator_position, "the number is larger than 1000"};
        if (least > most)
            return Error{operator_position, "the first number is larger than the second"};
        const bool is_lazy = take("?");
        const usize second_position = position_;
        if (u32 a, b; take("*") || take("+") || take("?") || take_count(a, b))
            return Error{second_position, "there is nothing to repeat"};
        // Flags such as (?i) are not a part of the text.
        if (syntax_.nodes[*part].kind == Kind::empty)
            return part;
        const bool can_be_empty = least == 0 || syntax_.nodes[*part].can_be_empty;
        const u32 children[] = {*part};
        return add_parent({.kind = Kind::repeat, .can_be_empty = can_be_empty, .is_lazy = is_lazy,
                           .least = least, .most = most}, children);
    }

    Result<u32> take_part() {
        const usize start = position_;
        const char32_t c = take();
        switch (c) {
        case '(': return take_group(start);
        case '[': return take_set(start);
        case '.': {
            Ranges ranges;
            if (!options_.dot_matches_newline)
                ranges.push({'\n', '\n'});
            return add_set(ranges, true);
        }
        case '^': return add_look(options_.multi_line ? look::line_start : look::text_start);
        case '$': return add_look(options_.multi_line ? look::line_end : look::text_end);
        case '\\': {
            switch (peek()) {
            case 'A': position_++; return add_look(look::text_start);
            case 'z': position_++; return add_look(look::text_end);
            case 'b': position_++; return add_look(look::word_edge);
            case 'B': position_++; return add_look(look::no_word_edge);
            }
            Ranges ranges;
            bool is_negated = false;
            if (take_class(ranges, is_negated))
                return add_set(ranges, is_negated);
            auto character = take_escape(start);
            if (!character)
                return character.error();
            return add_character(*character);
        }
        }
        return add_character(c);
    }

    // What follows a backslash, if it stands for several characters.
    bool take_class(Ranges& ranges, bool& is_negated) {
        const char32_t c = peek();
        switch (c | 32) {
        case 'd': ranges = {{'0', '9'}}; break;
        case 's': ranges = {{'\t', '\r'}, {' ', ' '}}; break;
        case 'w': ranges = {{'0', '9'}, {'A', 'Z'}, {'_', '_'}, {'a', 'z'}}; break;
        default: return false;
        }
        if (!is_letter(c))
            return false;
        is_negated = is_capital(c);
        position_++;
        return true;
    }

    // What follows a backslash, if it stands for one character.
    Result<char32_t> take_escape(usize start) {
        if (is_at_end())
            return Error{start, "something must follow the '\\'"};
        const char32_t c = take();
        switch (c) {
        case 'n': return U'\n';
        case 't': return U'\t';
        case 'r': return U'\r';
        case 'f': return U'\f';
        case 'v': return U'\v';
        case 'x': return take_hex(start, 2);
        case 'u': return take_hex(start, 4);
        }
        if (is_digit(c))
            return Error{start, "references to groups are not possible, because their time could "
                                "grow without limit"};
        if (is_letter(c) || c >= 0x80)
            return Error{start, "nothing is known by this name"};
        return c;
    }

    // "41" with so many digits, or any number of them in "{41}".
    Result<char32_t> take_hex(usize start, usize digits) {
        constexpr Str message = "the number of the character is not valid";
        Str number;
        if (take("{")) {
            auto end = text::position_of(pattern_.slice_from(position_), "}");
            if (!end)
                return Error{start, message};
            number = pattern_.slice(position_, position_ + *end);
            position_ += *end + 1;
        } else {
            if (pattern_.size() - position_ < digits)
                return Error{start, message};
            number = pattern_.slice_from(position_);
            usize size = 0;  // not in the middle of a character
            while (size < digits && static_cast<u8>(number[size]) < 0x80)
                size++;
            number = number.slice(0, size);
            if (size < digits)
                return Error{start, message};
            position_ += digits;
        }
        if (number.is_empty() || number[0] == '+' || number[0] == '-')
            return Error{start, message};
        auto value = text::parse<u32>(number, 16);
        if (!value || *value > last_character || (*value >= 0xd800 && *value <= 0xdfff))
            return Error{start, message};
        return static_cast<char32_t>(*value);
    }

    // What follows a '['.
    Result<u32> take_set(usize start) {
        Ranges ranges;
        const bool is_negated = take("^");
        for (bool is_first = true;; is_first = false) {
            if (is_at_end())
                return Error{start, "a ']' is missing"};
            if (!is_first && take("]"))
                return add_set(ranges, is_negated);
            const usize item = position_;
            bool is_range_possible = true;
            auto low = take_set_item(start, ranges, is_range_possible);
            if (!low)
                return low.error();
            // A '-' at the end is ordinary text.
            const Str rest = pattern_.slice_from(position_);
            if (!text::starts_with(rest, "-") || text::starts_with(rest, "-]") ||
                rest.size() == 1) {
                if (is_range_possible)
                    ranges.push({*low, *low});
                continue;
            }
            position_++;
            bool is_character = is_range_possible;
            auto high = take_set_item(start, ranges, is_character);
            if (!high)
                return high.error();
            if (!is_range_possible || !is_character)
                return Error{item, "a range needs a character on both sides"};
            if (*low > *high)
                return Error{item, "the range is the wrong way round"};
            ranges.push({*low, *high});
        }
    }

    // One character, or several that are added at once. Then `is_character` becomes false.
    Result<char32_t> take_set_item(usize start, Ranges& ranges, bool& is_character) {
        if (is_at_end())
            return Error{start, "a ']' is missing"};
        const usize item = position_;
        auto add_all = [&](const Ranges& some, bool is_negated) {
            char32_t next = 0;
            for (const CharacterRange& range : some) {
                if (!is_negated)
                    ranges.push(range);
                else if (range.low > next)
                    ranges.push({next, range.low - 1});
                next = range.high + 1;
            }
            if (is_negated)
                ranges.push({next, last_character});
            is_character = false;
            return char32_t(0);
        };
        if (take("[:")) {
            const bool is_negated = take("^");
            static constexpr struct {
                Str name;
                CharacterRange ranges[4];  // those that are not used are {0, 0}
            } classes[] = {
                {"alnum:]", {{'0', '9'}, {'A', 'Z'}, {'a', 'z'}}},
                {"alpha:]", {{'A', 'Z'}, {'a', 'z'}}},
                {"ascii:]", {{0, 0x7f}}},
                {"blank:]", {{'\t', '\t'}, {' ', ' '}}},
                {"cntrl:]", {{0, 0x1f}, {0x7f, 0x7f}}},
                {"digit:]", {{'0', '9'}}},
                {"graph:]", {{'!', '~'}}},
                {"lower:]", {{'a', 'z'}}},
                {"print:]", {{' ', '~'}}},
                {"punct:]", {{'!', '/'}, {':', '@'}, {'[', '`'}, {'{', '~'}}},
                {"space:]", {{'\t', '\r'}, {' ', ' '}}},
                {"upper:]", {{'A', 'Z'}}},
                {"word:]", {{'0', '9'}, {'A', 'Z'}, {'_', '_'}, {'a', 'z'}}},
                {"xdigit:]", {{'0', '9'}, {'A', 'F'}, {'a', 'f'}}},
            };
            for (const auto& known : classes) {
                if (!take(known.name))
                    continue;
                Ranges some;
                for (const CharacterRange& range : known.ranges)
                    if (range.high != 0)
                        some.push(range);
                return add_all(some, is_negated);
            }
            return Error{item, "there is no such class of characters"};
        }
        const char32_t c = take();
        if (c != '\\')
            return c;
        Ranges some;
        bool is_negated = false;
        if (take_class(some, is_negated))
            return add_all(some, is_negated);
        return take_escape(item);
    }

    // What follows a '('.
    Result<u32> take_group(usize start) {
        const SyntaxOptions before = options_;
        bool is_captured = true;
        String name;
        if (take("?")) {
            const Str rest = pattern_.slice_from(position_);
            const bool is_condition = text::starts_with(rest, "<=") || text::starts_with(rest, "<!");
            if (take("P<") || (!is_condition && take("<"))) {
                const usize name_start = position_;
                while (is_letter(peek()) || peek() == '_' ||
                       (position_ > name_start && is_digit(peek())))
                    position_++;
                name = String(pattern_.slice(name_start, position_));
                if (name.is_empty() || !take(">"))
                    return Error{start, "the name of the group is not valid"};
                for (const String& other : syntax_.names)
                    if (other == name)
                        return Error{start, "two groups have the same name"};
            } else {
                is_captured = false;
                if (peek() == '=' || peek() == '!' || peek() == '<')
                    return Error{start, "conditions for the text around a match are not possible"};
                for (bool value = true; peek() != ':' && peek() != ')';) {
                    if (take("-") && value)
                        value = false;
                    else if (take("i"))
                        options_.ignore_case = value;
                    else if (take("m"))
                        options_.multi_line = value;
                    else if (take("s"))
                        options_.dot_matches_newline = value;
                    else
                        return Error{start, "the form of the group is not known"};
                }
                if (take(")"))  // for the rest of the group around it
                    return add({});
                position_++;
            }
        }
        if (++depth_ > deepest)
            return Error{start, "there are too many groups inside of each other"};
        const u32 number = static_cast<u32>(syntax_.names.size());
        if (is_captured)
            syntax_.names.push(core::move(name));
        auto contents = take_alternatives();
        if (!contents)
            return contents;
        if (!take(")"))
            return Error{start, "a ')' is missing"};
        depth_--;
        options_ = before;
        if (!is_captured)
            return contents;
        const bool can_be_empty = syntax_.nodes[*contents].can_be_empty;
        const u32 children[] = {*contents};
        return add_parent({.kind = Kind::group, .can_be_empty = can_be_empty, .group = number},
                          children);
    }

    Str pattern_;
    usize position_ = 0;
    SyntaxOptions options_;
    Syntax syntax_;
    u32 depth_ = 0;
};

}  // namespace

Result<Syntax> parse_pattern(Str pattern, SyntaxOptions options) {
    return PatternParser(pattern, options).parse();
}
