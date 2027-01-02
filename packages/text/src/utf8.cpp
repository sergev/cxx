module text;

import core;

using core::u64, core::u8;

namespace text {

Decoded decode(Str text, core::Location at) {
    constexpr Decoded invalid{replacement_character, 1, false};
    auto byte = [&](usize i) -> char32_t { return static_cast<u8>(text.data()[i]); };

    core::check(!text.is_empty(), "there is no character in an empty text", at);
    char32_t first = byte(0);
    if (first < 0x80)
        return {first, 1, true};
    usize size = first >= 0xf0 ? 4 : first >= 0xe0 ? 3 : 2;
    if (first < 0xc2 || first > 0xf4 || size > text.size())
        return invalid;
    char32_t result = first & (0x7f >> size);
    for (usize i = 1; i < size; i++) {
        if ((byte(i) & 0xc0) != 0x80)
            return invalid;
        result = result << 6 | (byte(i) & 0x3f);
    }
    // Longer than necessary, half of a UTF-16 pair, or beyond Unicode.
    constexpr char32_t smallest[] = {0, 0, 0x80, 0x800, 0x10000};
    if (result < smallest[size] || (result >= 0xd800 && result < 0xe000) || result > 0x10ffff)
        return invalid;
    return {result, size, true};
}

core::Option<usize> position_of_invalid(core::Span<const u8> bytes) {
    Str rest(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    while (!rest.is_empty()) {
        // Most text is ASCII, where the highest bit of each byte is 0.
        if (static_cast<u8>(rest.data()[0]) < 0x80) {
            usize ascii = 1;
            for (u64 words[2]; ascii + 16 <= rest.size(); ascii += 16) {
                __builtin_memcpy(words, rest.data() + ascii, 16);
                if ((words[0] | words[1]) & 0x8080808080808080)
                    break;
            }
            rest = rest.slice_from(ascii);
            continue;
        }
        Decoded next = decode(rest);
        if (!next.is_valid)
            return bytes.size() - rest.size();
        rest = rest.slice_from(next.size);
    }
    return core::none;
}

core::Option<Str> as_utf8(core::Span<const u8> bytes) {
    if (position_of_invalid(bytes))
        return core::none;
    return Str(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

usize count_characters(Str text) {
    usize count = 0;
    for ([[maybe_unused]] char32_t c : characters(text))
        count++;
    return count;
}

}  // namespace text
