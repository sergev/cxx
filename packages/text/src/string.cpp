module text;

import core;
import alloc;

using core::u8;

namespace text {

String& String::operator=(String&& other) {
    core::swap(data_, other.data_);
    core::swap(size_, other.size_);
    core::swap(capacity_, other.capacity_);
    // Free the old text now, and not when `other` happens to be destroyed.
    if (this != &other) {
        alloc::release(other.data_, other.capacity_, 1);
        other.data_ = nullptr;
        other.size_ = other.capacity_ = 0;
    }
    return *this;
}

String::~String() {
    alloc::release(data_, capacity_, 1);
}

core::Result<String, InvalidUtf8> String::from_utf8(core::Span<const u8> bytes) {
    if (auto position = position_of_invalid(bytes))
        return InvalidUtf8{*position};
    return String(Str(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
}

String String::from_utf8_lossy(core::Span<const u8> bytes) {
    String result;
    Str rest(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    while (auto position = position_of_invalid(core::bytes_of(rest))) {
        result.append(rest.slice(0, *position));
        result.push(replacement_character);
        rest = rest.slice_from(*position + 1);
    }
    result.append(rest);
    return result;
}

void String::reserve(usize additional) {
    if (additional <= capacity_ - size_)
        return;
    core::check(additional <= core::max_of<usize> / 4, "out of memory");
    // Growing by half or more keeps the time per appended byte constant.
    usize capacity = core::max(size_ + additional, core::max(capacity_ + capacity_ / 2, 16));
    data_ = static_cast<char*>(alloc::resize(data_, capacity_, capacity, 1));
    capacity_ = capacity;
}

void String::append(Str text) {
    if (text.is_empty())
        return;
    // `text` may be inside this String, which is about to move.
    usize offset = reinterpret_cast<usize>(text.data()) - reinterpret_cast<usize>(data_);
    bool inside = data_ && offset < size_;
    reserve(text.size());
    __builtin_memcpy(data_ + size_, inside ? data_ + offset : text.data(), text.size());
    size_ += text.size();
}

void String::push(char character, Location at) {
    core::check(static_cast<u8>(character) < 0x80, "this is only a part of a character", at);
    append(Str(&character, 1));
}

void String::push(char32_t c, Location at) {
    core::check(c <= 0x10ffff && (c < 0xd800 || c >= 0xe000), "this is not a Unicode character", at);
    char bytes[4];
    usize size;
    if (c < 0x80) {
        bytes[0] = static_cast<char>(c);
        size = 1;
    } else {
        size = c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
        for (usize i = size - 1; i > 0; i--, c >>= 6)
            bytes[i] = static_cast<char>(0x80 | (c & 0x3f));
        bytes[0] = static_cast<char>((0xf00 >> size & 0xff) | c);
    }
    append(Str(bytes, size));
}

void String::check_boundary(usize position, Location at) const {
    if (position > size_)
        core::panic_index(position, size_, at);
    core::check(position == size_ || (static_cast<u8>(data_[position]) & 0xc0) != 0x80,
                "the position is inside a character", at);
}

void String::insert(usize position, Str text, Location at) {
    check_boundary(position, at);
    String tail(as_str().slice_from(position));
    String inserted(text);  // it may be a part of this String
    size_ = position;
    append(inserted);
    append(tail);
}

void String::truncate(usize size, Location at) {
    check_boundary(size, at);
    size_ = size;
}

String repeat(Str text, usize count) {
    usize size;
    core::check(!__builtin_mul_overflow(text.size(), count, &size), "out of memory");
    String result;
    result.reserve(size);
    for (usize i = 0; i < count; i++)
        result.append(text);
    return result;
}

// Changes the letters from `first` on, for 26 letters, into the other kind.
static String change_case(Str text, char first) {
    String result;
    result.reserve(text.size());
    for (char c : text) {
        if (c >= first && c < first + 26)
            c ^= 'a' ^ 'A';
        result.append(Str(&c, 1));
    }
    return result;
}

String to_ascii_lower(Str text) { return change_case(text, 'A'); }
String to_ascii_upper(Str text) { return change_case(text, 'a'); }

String to_hex(core::Span<const u8> bytes) {
    constexpr Str digits = "0123456789abcdef";
    String result;
    result.reserve(bytes.size() * 2);
    for (u8 byte : bytes) {
        result.push(digits[byte >> 4]);
        result.push(digits[byte & 15]);
    }
    return result;
}

}  // namespace text
