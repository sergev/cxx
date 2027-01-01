module text;

import core;

namespace text {

Option<usize> position_of(Str text, Str part) {
    if (part.is_empty())
        return usize(0);
    if (part.size() > text.size())
        return core::none;
    usize last = text.size() - part.size();
    char first = part.data()[0];
    for (usize i = 0; i <= last; i++)
        if (text.data()[i] == first && text.slice(i, i + part.size()) == part)
            return i;
    return core::none;
}

Option<usize> last_position_of(Str text, Str part) {
    if (part.size() > text.size())
        return core::none;
    for (usize i = text.size() - part.size() + 1; i-- > 0;)
        if (text.slice(i, i + part.size()) == part)
            return i;
    return core::none;
}

Option<Str> strip_prefix(Str text, Str prefix) {
    if (!starts_with(text, prefix))
        return core::none;
    return text.slice_from(prefix.size());
}

Option<Str> strip_suffix(Str text, Str suffix) {
    if (!ends_with(text, suffix))
        return core::none;
    return text.slice(0, text.size() - suffix.size());
}

bool is_same_ignoring_ascii_case(Str a, Str b) {
    auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; };
    if (a.size() != b.size())
        return false;
    for (usize i = 0; i < a.size(); i++)
        if (lower(a.data()[i]) != lower(b.data()[i]))
            return false;
    return true;
}

static bool is_space(char c) {
    return c == ' ' || (c >= '\t' && c <= '\r');
}

Str trim_start(Str text) {
    usize start = 0;
    while (start < text.size() && is_space(text.data()[start]))
        start++;
    return text.slice_from(start);
}

Str trim_end(Str text) {
    usize end = text.size();
    while (end > 0 && is_space(text.data()[end - 1]))
        end--;
    return text.slice(0, end);
}

Str trim(Str text) {
    return trim_start(trim_end(text));
}

Option<Halves> split_once(Str text, Str separator) {
    auto position = position_of(text, separator);
    if (!position)
        return core::none;
    return Halves{text.slice(0, *position), text.slice_from(*position + separator.size())};
}

void Split::Iterator::advance() {
    if (!rest_ || (lines_ && rest_->is_empty())) {
        at_end_ = true;
        return;
    }
    at_end_ = false;
    Str rest = *rest_;
    if (auto halves = split_once(rest, separator_)) {
        part_ = halves->before;
        rest_ = halves->after;
    } else {
        part_ = rest;
        rest_ = core::none;
    }
    if (lines_)
        part_ = strip_suffix(part_, "\r").value_or(part_);
}

Split::Iterator Split::begin() const {
    Iterator result;
    result.separator_ = separator_;
    result.rest_ = text_;
    result.lines_ = lines_;
    result.advance();
    return result;
}

Split split(Str text, Str separator, core::Location at) {
    core::check(!separator.is_empty(), "the separator is empty", at);
    Split result;
    result.text_ = text;
    result.separator_ = separator;
    return result;
}

Split lines(Str text) {
    Split result;
    result.text_ = text;
    result.separator_ = "\n";
    result.lines_ = true;
    return result;
}

}  // namespace text
