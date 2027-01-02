module regex;

import core;
import collections;
import text;

using Kind = Node::Kind;
using collections::Map;
using core::Span, core::u64;

static constexpr usize largest_slots = 4'000'000;  // for the steps of all groups together

namespace {

// Builds the steps from the end to the start, so each knows where to go on.
class Compiler {
public:
    Compiler(const Syntax& syntax, bool is_reversed, usize limit)
        : syntax_(syntax), is_reversed_(is_reversed), limit_(limit) {}

    regex::Result<Program> compile() {
        program_.slot_count = is_reversed_ ? 0 : static_cast<u32>(2 * syntax_.names.size());
        u32 next = add({Step::Kind::match});
        if (!is_reversed_)
            next = add({Step::Kind::save, next, 1});
        next = add_node(syntax_.root, next);
        if (!is_reversed_)
            next = add({Step::Kind::save, next, 0});
        program_.start = next;
        // Skips as few bytes as possible.
        const u32 split = add({Step::Kind::split, next});
        const u32 any = add({Step::Kind::bytes, static_cast<u32>(program_.ranges.size()), 1});
        program_.ranges.push({0, 255, split});
        program_.steps[split].other = any;
        program_.searching = split;
        if (is_too_large_ || program_.steps.size() * program_.slot_count > largest_slots)
            return regex::Error{0, "the pattern is too large"};
        find_classes();
        return core::move(program_);
    }

private:
    u32 add(Step step) {
        if (program_.steps.size() + program_.ranges.size() >= limit_)
            is_too_large_ = true;
        else
            program_.steps.push(step);
        return static_cast<u32>(program_.steps.size()) - 1;
    }

    u32 child(const Node& node, usize index) const { return syntax_.children[node.first + index]; }

    u32 add_node(u32 number, u32 next) {
        const Node& node = syntax_.nodes[number];
        if (is_too_large_)
            return 0;
        switch (node.kind) {
        case Kind::empty: return next;
        case Kind::character: {
            const CharacterRange range[] = {{node.character, node.character}};
            return add_set(range, next);
        }
        case Kind::set:
            return add_set(syntax_.ranges.slice(node.first, node.first + node.count), next);
        case Kind::look: {
            u8 look = node.look;
            if (is_reversed_)
                look = look == look::text_start   ? look::text_end
                       : look == look::text_end   ? look::text_start
                       : look == look::line_start ? look::line_end
                       : look == look::line_end   ? look::line_start
                                                  : look;
            program_.looks |= look;
            return add({Step::Kind::look, next, look});
        }
        case Kind::sequence:
            for (usize i = 0; i < node.count; i++)
                next = add_node(child(node, is_reversed_ ? i : node.count - 1 - i), next);
            return next;
        case Kind::alternatives: {
            u32 result = add_node(child(node, node.count - 1), next);
            for (usize i = node.count - 1; i-- > 0 && !is_too_large_;)
                result = add({Step::Kind::split, add_node(child(node, i), next), result});
            return result;
        }
        case Kind::repeat: return add_repeat(node, next);
        case Kind::group: {
            if (is_reversed_)
                return add_node(child(node, 0), next);
            next = add({Step::Kind::save, next, 2 * node.group + 1});
            next = add_node(child(node, 0), next);
            return add({Step::Kind::save, next, 2 * node.group});
        }
        }
        return next;
    }

    // Goes on at `first` if possible, or the other way round.
    u32 add_split(u32 first, u32 second, bool is_lazy) {
        return add({Step::Kind::split, is_lazy ? second : first, is_lazy ? first : second});
    }

    u32 add_repeat(const Node& node, u32 next) {
        const u32 part = child(node, 0);
        u32 result = next, copies = node.least;
        if (node.most == Node::unlimited) {
            // The loop comes after the part, which is there at least once. If the part can be
            // empty, this also makes sure that it is tried before giving up.
            const u32 loop = add({Step::Kind::split});
            const u32 entry = add_node(part, loop);
            if (is_too_large_)
                return 0;
            program_.steps[loop] = {Step::Kind::split, node.is_lazy ? next : entry,
                                    node.is_lazy ? entry : next};
            if (copies > 0) {
                result = entry;
                copies--;
            } else {
                result = loop;
                if (syntax_.nodes[part].can_be_empty)
                    result = add_split(entry, next, node.is_lazy);
            }
        } else {
            for (u32 i = node.least; i < node.most && !is_too_large_; i++)
                result = add_split(add_node(part, result), next, node.is_lazy);
        }
        for (u32 i = 0; i < copies && !is_too_large_; i++)
            result = add_node(part, result);
        return result;
    }

    // Several characters become ranges for each of their bytes. Equal endings are used together.
    u32 add_set(Span<const CharacterRange> ranges, u32 next) {
        Vec<ByteRange> first;
        Map<u64, u32> known;
        for (const CharacterRange& range : ranges)
            add_characters(range.low, range.high, next, first, known);
        const u32 start = static_cast<u32>(program_.ranges.size());
        if (program_.steps.size() + start + first.size() >= limit_) {
            is_too_large_ = true;
            return 0;
        }
        program_.ranges.append(first);
        return add({Step::Kind::bytes, start, static_cast<u32>(first.size())});
    }

    void add_characters(u32 low, u32 high, u32 next, Vec<ByteRange>& first, Map<u64, u32>& known) {
        if (low > high || is_too_large_)
            return;
        auto split_at = [&](u32 last) {
            add_characters(low, last, next, first, known);
            add_characters(last + 1, high, next, first, known);
        };
        // All must have the same number of bytes,
        for (u32 last : {0x7fu, 0x7ffu, 0xffffu})
            if (low <= last && last < high)
                return split_at(last);
        if (low <= 0xdfff && high >= 0xd800) {  // these do not exist
            add_characters(low, 0xd7ff, next, first, known);
            add_characters(0xe000, high, next, first, known);
            return;
        }
        u8 from[4], to[4];
        const usize size = encode(low, from);
        // and if one byte is different, all combinations of those after it must be possible.
        for (usize i = 1; i < size; i++) {
            const u32 rest = (1u << (6 * i)) - 1;
            if ((low & ~rest) == (high & ~rest))
                continue;
            if ((low & rest) != 0)
                return split_at(low | rest);
            if ((high & rest) != rest)
                return split_at((high & ~rest) - 1);
        }
        (void)encode(high, to);
        for (usize i = 0; i + 1 < size; i++) {
            const usize place = is_reversed_ ? i : size - 1 - i;
            const u64 key = from[place] | u64(to[place]) << 8 | u64(next) << 16;
            if (auto same = known.find(key)) {
                next = *same;
                continue;
            }
            const ByteRange range{from[place], to[place], next};
            next = add({Step::Kind::bytes, static_cast<u32>(program_.ranges.size()), 1});
            program_.ranges.push(range);
            known.insert(key, next);
        }
        const usize place = is_reversed_ ? size - 1 : 0;
        first.push({from[place], to[place], next});
    }

    static usize encode(u32 c, u8* bytes) {
        if (c < 0x80) {
            bytes[0] = static_cast<u8>(c);
            return 1;
        }
        const usize size = c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
        for (usize i = size - 1; i > 0; i--, c >>= 6)
            bytes[i] = static_cast<u8>(0x80 | (c & 0x3f));
        bytes[0] = static_cast<u8>((0xf00 >> size) | c);
        return size;
    }

    void find_classes() {
        bool begins[257] = {};
        auto add = [&](u32 low, u32 high) { begins[low] = begins[high + 1] = true; };
        for (const ByteRange& range : program_.ranges)
            add(range.low, range.high);
        if (program_.looks & look::lines)
            add('\n', '\n');
        if (program_.looks & look::words) {
            add('0', '9');
            add('A', 'Z');
            add('_', '_');
            add('a', 'z');
        }
        u32 current = 0;
        for (u32 byte = 0; byte < 256; byte++) {
            current += byte > 0 && begins[byte];
            program_.classes[byte] = static_cast<u8>(current);
        }
        program_.class_count = current + 1;
    }

    const Syntax& syntax_;
    bool is_reversed_;
    usize limit_;
    bool is_too_large_ = false;
    Program program_;
};

}  // namespace

regex::Result<Program> compile_program(const Syntax& syntax, bool is_reversed, usize limit) {
    return Compiler(syntax, is_reversed, limit).compile();
}

// Appends what each match has at its start. Returns false if something else follows.
static bool add_prefix(const Syntax& syntax, u32 number, Facts& facts) {
    const Node& node = syntax.nodes[number];
    switch (node.kind) {
    case Kind::empty: return true;
    case Kind::character: facts.prefix.push(node.character); return true;
    case Kind::look: facts.is_literal = false; return true;
    case Kind::group:
        facts.is_literal = false;
        return add_prefix(syntax, syntax.children[node.first], facts);
    case Kind::sequence:
        for (usize i = 0; i < node.count; i++)
            if (!add_prefix(syntax, syntax.children[node.first + i], facts))
                return false;
        return true;
    case Kind::repeat:
        facts.is_literal = false;
        if (node.least > 0)
            (void)add_prefix(syntax, syntax.children[node.first], facts);
        return false;
    default: facts.is_literal = false; return false;
    }
}

static bool is_at_text_start(const Syntax& syntax, u32 number) {
    const Node& node = syntax.nodes[number];
    switch (node.kind) {
    case Kind::look: return node.look == look::text_start;
    case Kind::group:
    case Kind::sequence: return is_at_text_start(syntax, syntax.children[node.first]);
    case Kind::repeat:
        return node.least > 0 && is_at_text_start(syntax, syntax.children[node.first]);
    case Kind::alternatives:
        for (usize i = 0; i < node.count; i++)
            if (!is_at_text_start(syntax, syntax.children[node.first + i]))
                return false;
        return true;
    default: return false;
    }
}

Facts find_facts(const Syntax& syntax) {
    Facts facts;
    (void)add_prefix(syntax, syntax.root, facts);
    facts.is_anchored = is_at_text_start(syntax, syntax.root);
    return facts;
}
