module regex;

import core;
import collections;

using core::Span;

static u8 looks_at(Str text, usize position) {
    const char* data = text.data();
    const bool is_start = position == 0, is_end = position == text.size();
    const bool is_after_word = !is_start && is_word_byte(static_cast<u8>(data[position - 1]));
    const bool is_before_word = !is_end && is_word_byte(static_cast<u8>(data[position]));
    return (is_start ? look::text_start : 0) | (is_end ? look::text_end : 0) |
           (is_start || data[position - 1] == '\n' ? look::line_start : 0) |
           (is_end || data[position] == '\n' ? look::line_end : 0) |
           (is_after_word != is_before_word ? look::word_edge : look::no_word_edge);
}

// Adds threads for a step and all that can be reached from it without using a byte.
void ThreadMachine::add(Threads& threads, u32 first, Str text, usize position) {
    const u8 looks = program_.looks != 0 ? looks_at(text, position) : 0;
    const usize count = program_.slot_count;
    tasks_.push({first, no_slot, 0});
    while (!tasks_.is_empty()) {
        const Task task = *tasks_.pop();
        if (task.slot != no_slot) {
            places_[task.slot] = task.value;
            continue;
        }
        u32 current = task.step;
        while (threads.steps.insert(current)) {
            const Step& step = program_.steps.data()[current];
            if (step.kind == Step::Kind::split) {
                tasks_.push({step.other, no_slot, 0});
            } else if (step.kind == Step::Kind::save) {
                tasks_.push({0, step.other, places_[step.other]});
                places_[step.other] = position;
            } else if (step.kind != Step::Kind::look) {
                __builtin_memcpy(threads.slots.data() + current * count, places_.data(),
                                 count * sizeof(usize));
                break;
            } else if ((step.other & looks) == 0) {
                break;
            }
            current = step.next;
        }
    }
}

bool ThreadMachine::find(Str text, usize from, usize end, bool is_anchored) {
    const usize count = program_.slot_count;
    if (!current_) {
        const usize size = program_.steps.size();
        current_ = Threads{StepSet(size), Vec<usize>::filled(size * count, nowhere)};
        next_ = Threads{StepSet(size), Vec<usize>::filled(size * count, nowhere)};
        places_ = Vec<usize>::filled(count, nowhere);
    }
    current_->steps.clear();
    bool has_match = false;
    for (usize position = from;; position++) {
        if (!has_match && (!is_anchored || position == from)) {
            for (usize& place : places_)
                place = nowhere;
            add(*current_, program_.start, text, position);
        }
        if (current_->steps.is_empty() && (has_match || is_anchored))
            return has_match;
        next_->steps.clear();
        for (u32 number : current_->steps) {
            const Step& step = program_.steps.data()[number];
            if (step.kind != Step::Kind::bytes && step.kind != Step::Kind::match)
                continue;
            const Span<const usize> mine(current_->slots.data() + number * count, count);
            if (step.kind == Step::Kind::match) {
                slots.clear();
                slots.append(mine);
                has_match = true;
                break;  // everything after it is less preferred
            }
            if (position == end)
                continue;
            const u8 byte = static_cast<u8>(text.data()[position]);
            for (const ByteRange& range : Span(program_.ranges.data() + step.next, step.other))
                if (range.low <= byte && byte <= range.high) {
                    __builtin_memcpy(places_.data(), mine.data(), count * sizeof(usize));
                    add(*next_, range.next, text, position + 1);
                }
        }
        if (position == end)
            return has_match;
        core::swap(current_, next_);
    }
}
