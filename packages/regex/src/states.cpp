module regex;

import core;
import collections;
import text;

using core::Span, core::u64;

StateMachine::StateMachine(const Program& program, bool is_longest, usize memory, Str prefix)
    : program_(program),
      is_longest_(is_longest),
      memory_(core::min(memory, usize(1) << 28)),
      prefix_(prefix),
      width_(1),
      current_(program.steps.size()),
      next_(program.steps.size()) {
    while (width_ < program.class_count + 1)
        width_ *= 2;
    for (u32 byte = 256; byte-- > 0;)
        examples_[program.classes[byte]] = static_cast<u8>(byte);
    clear();
}

void StateMachine::clear() {
    table_.clear();
    rows_.clear();
    steps_.clear();
    buckets_ = Vec<u32>::filled(64, 0);
    for (auto& some : starts_)
        for (State& start : some)
            start = is_unknown;
    // Row 0 is for the state without steps.
    rows_.push({0, 0, 0, 0, is_dead});
    table_.resize(width_, is_dead);
}

// Adds a step and all that can be reached without using a byte, if these conditions are true.
void StateMachine::follow(StepSet& set, u32 step, u8 known) {
    stack_.push(step);
    while (!stack_.is_empty()) {
        u32 current = *stack_.pop();
        while (set.insert(current)) {
            const Step& here = program_.steps.data()[current];
            if (here.kind == Step::Kind::split)
                stack_.push(here.other);
            else if (here.kind != Step::Kind::save &&
                     (here.kind != Step::Kind::look || (here.other & known) == 0))
                break;
            current = here.next;
        }
    }
}

// Adds a step to a state. If there are conditions in the program, the next byte must be known
// before it is clear what can be reached from there, and in which order. Then only the step itself
// is added.
void StateMachine::add_step(StepSet& set, u32 step) {
    if (program_.looks == 0)
        follow(set, step, 0);
    else
        (void)set.insert(step);
}

static u64 mix(u64 hash, u64 value) {
    hash = (hash ^ value) * 0x9e37'79b9'7f4a'7c15;
    return hash ^ hash >> 32;
}

usize StateMachine::find_bucket(const Row& wanted) const {
    const u32* steps = steps_.data() + wanted.first;
    u64 hash = mix(wanted.flags, wanted.known);
    for (u32 i = 0; i < wanted.count; i++)
        hash = mix(hash, steps[i]);
    const usize last = buckets_.size() - 1;
    for (usize at = hash & last;; at = (at + 1) & last) {
        if (buckets_[at] == 0)
            return at;
        const Row& row = rows_[buckets_[at]];
        if (row.count == wanted.count && row.flags == wanted.flags && row.known == wanted.known &&
            __builtin_memcmp(steps_.data() + row.first, steps, row.count * sizeof(u32)) == 0)
            return at;
    }
}

// Finds or makes the state with the steps in `next_`.
StateMachine::State StateMachine::add_state(u8 flags, u8 known, State tags) {
    Row row{static_cast<u32>(steps_.size()), 0, flags, known, tags};
    for (u32 number : next_) {
        const Step::Kind kind = program_.steps.data()[number].kind;
        if (program_.looks != 0 || kind == Step::Kind::bytes || kind == Step::Kind::match)
            steps_.push(number);
    }
    row.count = static_cast<u32>(steps_.size()) - row.first;
    // What nobody asks for would only make more states.
    row.known &= program_.looks;
    if ((program_.looks & look::words) == 0 || row.count == 0)
        row.flags &= matches;
    if (row.count == 0) {
        row.known = 0;
        if (row.flags == 0)
            return is_dead;
    }
    if (row.flags & matches)
        row.tags |= is_match;
    else if (!prefix_.is_empty() && row.count == 1 && steps_[row.first] == program_.searching)
        row.tags |= is_start;

    if (rows_.size() * 2 >= buckets_.size()) {
        buckets_ = Vec<u32>::filled(buckets_.size() * 2, 0);
        for (u32 number = 1; number < rows_.size(); number++)
            buckets_[find_bucket(rows_[number])] = number;
    }
    const usize bucket = find_bucket(row);
    if (const u32 number = buckets_[bucket]; number != 0) {
        steps_.truncate(row.first);
        return (number * width_) | rows_[number].tags;
    }
    const u32 number = static_cast<u32>(rows_.size());
    buckets_[bucket] = number;
    rows_.push(row);
    table_.resize(table_.size() + width_, is_unknown);
    return (number * width_) | row.tags;
}

StateMachine::Before StateMachine::before(Str text, usize position) {
    if (position == 0)
        return Before::text_start;
    const u8 byte = static_cast<u8>(text.data()[position - 1]);
    return byte == '\n' ? Before::new_line : is_word_byte(byte) ? Before::word : Before::other;
}

StateMachine::State StateMachine::start_state(Before before, bool is_anchored) {
    State& start = starts_[is_anchored][static_cast<u8>(before)];
    if (start == is_unknown) {
        const u8 known = before == Before::text_start ? look::text_start | look::line_start
                         : before == Before::new_line ? look::line_start
                                                      : 0;
        next_.clear();
        add_step(next_, is_anchored ? program_.start : program_.searching);
        start = add_state(before == Before::word ? after_word : 0, known,
                          is_anchored || prefix_.is_empty() ? 0 : is_start);
    }
    return start;
}

// Calculates what was not known. A match is only noticed with the byte after it, because this byte
// decides about conditions at its end.
StateMachine::State StateMachine::next_state(State state, u32 byte_class, usize position) {
    const Row row = rows_[(state & place) / width_];
    const bool is_end = byte_class == program_.class_count;
    const u8 byte = is_end ? 0 : examples_[byte_class];
    const bool is_line_end = !is_end && byte == '\n', is_word = !is_end && is_word_byte(byte);

    current_.clear();
    const u8 known = row.known | (is_end ? look::text_end | look::line_end : 0) |
                     (is_line_end ? look::line_end : 0) |
                     (bool(row.flags & after_word) != is_word ? look::word_edge
                                                              : look::no_word_edge);
    for (u32 i = 0; i < row.count; i++) {
        const u32 step = steps_.data()[row.first + i];
        if (program_.looks == 0)
            (void)current_.insert(step);
        else
            follow(current_, step, known);
    }

    next_.clear();
    u8 flags = is_word ? after_word : 0;
    const u8 next_known = is_line_end ? look::line_start : 0;
    for (u32 number : current_) {
        const Step& step = program_.steps.data()[number];
        if (step.kind == Step::Kind::match) {
            flags |= matches;
            if (!is_longest_)
                break;  // everything after it is less preferred
        } else if (step.kind == Step::Kind::bytes && !is_end) {
            for (const ByteRange& range : Span(program_.ranges.data() + step.next, step.other))
                if (range.low <= byte && byte <= range.high)
                    add_step(next_, range.next);
        }
    }

    const usize used = (table_.size() + steps_.size() + buckets_.size()) * sizeof(u32) +
                       rows_.size() * sizeof(Row);
    if (used > memory_) {
        // If this happens after a few bytes each time, the other machine is faster.
        const usize distance = core::max(position, cleared_at_) - core::min(position, cleared_at_);
        if (distance < 10 * rows_.size())
            return gave_up;
        cleared_at_ = position;
        clear();
        return add_state(flags, next_known, 0);
    }
    const State next = add_state(flags, next_known, 0);
    table_[(state & place) + byte_class] = next;
    return next;
}

StateMachine::Outcome StateMachine::find_end(Str text, usize from, bool is_anchored,
                                             bool is_first_enough) {
    const u8* bytes = reinterpret_cast<const u8*>(text.data());
    const u8* classes = program_.classes;
    const usize size = text.size();
    const bool has_prefix = !is_anchored && !prefix_.is_empty();
    Outcome outcome{Status::missing};
    usize position = from;
    cleared_at_ = from;
    if (has_prefix) {
        auto next = text::position_of(text.slice_from(position), prefix_);
        if (!next)
            return outcome;
        position += *next;
    }
    State state = start_state(before(text, position), is_anchored);
    const State* table = table_.data();
    while (position < size) {
        State next = table[(state & place) + classes[bytes[position]]];
        if (next >= is_start) {
            if (next & is_unknown) {
                next = next_state(state, classes[bytes[position]], position);
                if (next == gave_up)
                    return {Status::gave_up};
                table = table_.data();
            }
            if (next & is_dead)
                return outcome;
            if (next & is_match) {
                outcome = {Status::found, position};
                if (is_first_enough)
                    return outcome;
            }
            if (next & is_start) {  // nothing has begun, so go to the next place where it can
                position++;
                auto start = text::position_of(text.slice_from(position), prefix_);
                if (!start)
                    return outcome;
                position += *start;
                state = *start == 0 ? next : start_state(before(text, position), is_anchored);
                table = table_.data();
                continue;
            }
        }
        state = next;
        position++;
    }
    State next = table[(state & place) + program_.class_count];
    if (next & is_unknown)
        next = next_state(state, program_.class_count, position);
    if (next == gave_up)
        return {Status::gave_up};
    if (next & is_match)
        outcome = {Status::found, size};
    return outcome;
}

StateMachine::Outcome StateMachine::find_start(Str text, usize from, usize end) {
    const u8* bytes = reinterpret_cast<const u8*>(text.data());
    const u8* classes = program_.classes;
    Outcome outcome{Status::missing};
    cleared_at_ = end;
    const Before after = end == text.size()       ? Before::text_start
                         : bytes[end] == '\n'     ? Before::new_line
                         : is_word_byte(bytes[end]) ? Before::word
                                                  : Before::other;
    State state = start_state(after, true);
    for (usize position = end;; position--) {
        // The byte before `from` is only for conditions.
        const u32 byte_class = position > 0 ? classes[bytes[position - 1]] : program_.class_count;
        State next = table_.data()[(state & place) + byte_class];
        if (next & is_unknown) {
            next = next_state(state, byte_class, position);
            if (next == gave_up)
                return {Status::gave_up};
        }
        if (next & is_match)
            outcome = {Status::found, position};
        if ((next & is_dead) || position == from)
            return outcome;
        state = next;
    }
}
