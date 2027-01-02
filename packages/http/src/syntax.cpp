module http;

import core;
import text;

bool is_token(Str text) {
    for (char c : text)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              text::contains("!#$%&'*+-.^_`|~", Str(&c, 1))))
            return false;
    return !text.is_empty();
}

bool is_same(Str a, Str b) {
    return text::is_same_ignoring_ascii_case(a, b);
}

Option<u64> parse_number(Str text, core::u32 base) {
    if (text.is_empty() || text[0] == '+' || text[0] == '-')
        return core::none;
    auto number = text::parse<u64>(text, base);
    if (!number)
        return core::none;
    return *number;
}
