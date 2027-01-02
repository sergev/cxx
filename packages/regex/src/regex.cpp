module regex;

import core;
import alloc;
import collections;
import sync;
import text;

using regex::Match;

namespace {

// What one search needs, and changes.
struct Workspace {
    StateMachine ends, starts;
    ThreadMachine threads;
};

}  // namespace

struct Compiled {
    String pattern;
    Syntax syntax;
    Facts facts;
    Program program, reversed;
    usize memory;
    bool can_be_empty;
    // Those that nobody uses now.
    sync::Mutex<Vec<alloc::Box<Workspace>>> workspaces{};

    alloc::Box<Workspace> take_workspace() {
        if (auto workspace = workspaces.lock()->pop())
            return *core::move(workspace);
        const Str prefix = facts.is_anchored ? Str() : facts.prefix.as_str();
        return alloc::Box<Workspace>::make(
            StateMachine(program, false, memory / 2, prefix),
            StateMachine(reversed, true, memory / 2, Str()), ThreadMachine(program));
    }
    void give_back(alloc::Box<Workspace> workspace) {
        workspaces.lock()->push(core::move(workspace));
    }

    Option<Match> find(Workspace& workspace, Str text, usize from);
};

// Whether a character of the text begins here, or the text ends.
static bool is_between_characters(Str text, usize position) {
    return position >= text.size() || (static_cast<u8>(text.data()[position]) & 0xc0) != 0x80;
}

static usize next_character(Str text, usize position) {
    do
        position++;
    while (!is_between_characters(text, position));
    return position;
}

Option<Match> Compiled::find(Workspace& workspace, Str text, usize from) {
    using Status = StateMachine::Status;
    for (;;) {
        if (facts.is_anchored && from > 0)
            return core::none;
        Option<Match> match;
        bool is_done = false;
        if (memory > 0) {
            auto end = workspace.ends.find_end(text, from, facts.is_anchored, false);
            if (end.status == Status::missing)
                return core::none;
            if (end.status == Status::found) {
                auto start = facts.is_anchored
                                 ? StateMachine::Outcome{Status::found, from}
                                 : workspace.starts.find_start(text, from, end.position);
                core::check(start.status != Status::missing, "the start of a match is not found");
                if (start.status == Status::found) {
                    match = Match{start.position, text.slice(start.position, end.position)};
                    is_done = true;
                }
            }
        }
        if (!is_done) {
            if (!workspace.threads.find(text, from, text.size(), facts.is_anchored))
                return core::none;
            const auto& slots = workspace.threads.slots;
            match = Match{slots[0], text.slice(slots[0], slots[1])};
        }
        // The machines see only bytes, so they can find nothing in the middle of a character.
        if (!match->text.is_empty() || is_between_characters(text, match->position))
            return match;
        from = next_character(text, match->position);
    }
}

namespace regex {

Regex::Regex(const sync::Arc<Compiled>& compiled) : compiled_(compiled) {}
Regex::Regex(Regex&& other) = default;
Regex& Regex::operator=(Regex&& other) = default;
Regex::~Regex() = default;
Regex Regex::clone() const { return Regex(compiled_); }

Captures::Captures(Vec<Option<Match>> groups, const sync::Arc<Compiled>& compiled)
    : groups_(core::move(groups)), compiled_(compiled) {}
Captures::Captures(Captures&& other) = default;
Captures& Captures::operator=(Captures&& other) = default;
Captures::~Captures() = default;

Result<Regex> Regex::compile(Str pattern, const Options& options) {
    auto syntax = parse_pattern(pattern, {options.ignore_case, options.multi_line,
                                          options.dot_matches_newline});
    if (!syntax)
        return syntax.error();
    auto program = compile_program(*syntax, false, options.size_limit);
    if (!program)
        return program.error();
    auto reversed = compile_program(*syntax, true, options.size_limit);
    if (!reversed)
        return reversed.error();
    Facts facts = find_facts(*syntax);
    const bool can_be_empty = syntax->nodes[syntax->root].can_be_empty;
    return Regex(sync::Arc<Compiled>::make(String(pattern), *core::move(syntax), core::move(facts),
                                           *core::move(program), *core::move(reversed),
                                           options.memory_limit, can_be_empty));
}

Str Regex::pattern() const { return compiled_->pattern; }
usize Regex::group_count() const { return compiled_->syntax.names.size(); }

Str Regex::group_name(usize group, Location at) const {
    core::check(group < group_count(), "there is no such group", at);
    return compiled_->syntax.names[group];
}

bool Regex::is_match(Str text) const {
    Compiled& compiled = *compiled_;
    if (compiled.can_be_empty)  // perhaps only in the middle of a character
        return bool(find(text));
    if (compiled.facts.is_literal)
        return text::contains(text, compiled.facts.prefix);
    auto workspace = compiled.take_workspace();
    auto outcome = StateMachine::Outcome{StateMachine::Status::gave_up};
    if (compiled.memory > 0)
        outcome = workspace->ends.find_end(text, 0, compiled.facts.is_anchored, true);
    const bool result = outcome.status == StateMachine::Status::gave_up
                            ? bool(compiled.find(*workspace, text, 0))
                            : outcome.status == StateMachine::Status::found;
    compiled.give_back(core::move(workspace));
    return result;
}

Option<Match> Regex::find(Str text, usize from, Location at) const {
    core::check(from <= text.size(), "the search begins after the end of the text", at);
    Compiled& compiled = *compiled_;
    const Str literal = compiled.facts.prefix;
    if (compiled.facts.is_literal && !literal.is_empty()) {
        auto position = text::position_of(text.slice_from(from), literal);
        if (!position)
            return core::none;
        from += *position;
        return Match{from, text.slice(from, from + literal.size())};
    }
    auto workspace = compiled.take_workspace();
    auto match = compiled.find(*workspace, text, from);
    compiled.give_back(core::move(workspace));
    return match;
}

Option<Captures> Regex::captures(Str text, usize from, Location at) const {
    auto match = find(text, from, at);
    if (!match)
        return core::none;
    Vec<Option<Match>> groups;
    groups.push(*match);
    Compiled& compiled = *compiled_;
    if (group_count() > 1) {
        auto workspace = compiled.take_workspace();
        const auto& slots = workspace->threads.slots;
        core::check(workspace->threads.find(text, match->position, match->end(), true) &&
                        slots[1] == match->end(), "the groups of a match are not found");
        for (usize i = 1; i < group_count(); i++) {
            const usize start = slots[2 * i], end = slots[2 * i + 1];
            if (start == ThreadMachine::nowhere || end == ThreadMachine::nowhere)
                groups.push(core::none);
            else
                groups.push(Match{start, text.slice(start, end)});
        }
        compiled.give_back(core::move(workspace));
    }
    return Captures(core::move(groups), compiled_);
}

Option<Match> Captures::operator[](usize group, Location at) const {
    core::check(group < groups_.size(), "there is no such group", at);
    return groups_[group];
}

static Option<usize> find_group(const Compiled& compiled, Str name) {
    if (!name.is_empty())
        for (usize i = 1; i < compiled.syntax.names.size(); i++)
            if (compiled.syntax.names[i] == name)
                return i;
    return core::none;
}

Option<Match> Captures::operator[](Str name, Location at) const {
    auto group = find_group(*compiled_, name);
    core::check(bool(group), "there is no group with this name", at);
    return groups_[*group];
}

Matches::Iterator Matches::begin() const {
    Iterator result;
    result.regex_ = regex_;
    result.text_ = text_;
    result.match_ = regex_->find(text_);
    return result;
}

void Matches::Iterator::advance() {
    const usize end = match_->end();
    usize from = match_->text.is_empty() ? next_character(text_, end) : end;
    match_ = from <= text_.size() ? regex_->find(text_, from) : core::none;
    if (match_ && match_->text.is_empty() && match_->position == end) {
        from = next_character(text_, end);
        match_ = from <= text_.size() ? regex_->find(text_, from) : core::none;
    }
}

Vec<Str> Regex::split(Str text) const {
    Vec<Str> parts;
    usize start = 0;
    for (const Match& match : find_all(text)) {
        parts.push(text.slice(start, match.position));
        start = match.end();
    }
    parts.push(text.slice_from(start));
    return parts;
}

namespace {

// A part of a replacement: text, or a group.
struct Piece {
    Str text;
    Option<usize> group;
};

}  // namespace

static Vec<Piece> parse_replacement(const Compiled& compiled, Str text, Location at) {
    constexpr Str message = "a '$' in the replacement must be followed by a '$' or a group that "
                            "exists";
    Vec<Piece> pieces;
    while (auto position = text::position_of(text, "$")) {
        pieces.push({text.slice(0, *position), core::none});
        text = text.slice_from(*position + 1);
        if (text::starts_with(text, "$")) {
            pieces.push({text.slice(0, 1), core::none});
            text = text.slice_from(1);
            continue;
        }
        Str name;
        if (auto rest = text::strip_prefix(text, "{")) {
            auto halves = text::split_once(*rest, "}");
            core::check(bool(halves), message, at);
            name = halves->before;
            text = halves->after;
        } else {
            usize size = 0;
            while (size < text.size() && text[size] >= '0' && text[size] <= '9')
                size++;
            name = text.slice(0, size);
            text = text.slice_from(size);
        }
        core::check(!name.is_empty(), message, at);
        auto group = find_group(compiled, name);
        if (name[0] >= '0' && name[0] <= '9')  // no name can begin like this
            if (auto number = text::parse<usize>(name);
                number && *number < compiled.syntax.names.size())
                group = *number;
        core::check(bool(group), message, at);
        pieces.push({Str(), group});
    }
    pieces.push({text, core::none});
    return pieces;
}

String Regex::replace(Str text, Str replacement, bool is_once, Location at) const {
    const Vec<Piece> pieces = parse_replacement(*compiled_, replacement, at);
    bool needs_groups = false;
    for (const Piece& piece : pieces)
        needs_groups |= piece.group && *piece.group > 0;
    String result;
    usize start = 0;
    for (const Match& match : find_all(text)) {
        result.append(text.slice(start, match.position));
        start = match.end();
        Option<Captures> captures;
        if (needs_groups)
            captures = this->captures(text, match.position);
        for (const Piece& piece : pieces) {
            if (!piece.group)
                result.append(piece.text);
            else if (*piece.group == 0)
                result.append(match.text);
            else if (auto group = (*captures)[*piece.group])
                result.append(group->text);
        }
        if (is_once)
            break;
    }
    result.append(text.slice_from(start));
    return result;
}

String Regex::replace_all(Str text, Str replacement, Location at) const {
    return replace(text, replacement, false, at);
}

String Regex::replace_first(Str text, Str replacement, Location at) const {
    return replace(text, replacement, true, at);
}

String Regex::replace_all(Str text, core::FunctionRef<String(const Captures&)> function) const {
    String result;
    usize start = 0;
    for (const Match& match : find_all(text)) {
        result.append(text.slice(start, match.position));
        result.append(function(*captures(text, match.position)));
        start = match.end();
    }
    result.append(text.slice_from(start));
    return result;
}

String escape(Str text) {
    String result;
    for (usize i = 0; i < text.size(); i++) {
        if (text::contains("\\.+*?()|[]{}^$-", text.slice(i, i + 1)))
            result.push('\\');
        result.append(text.slice(i, i + 1));
    }
    return result;
}

}  // namespace regex
