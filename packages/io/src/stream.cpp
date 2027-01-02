module io;

import core;
import sys;
import text;

namespace io {

static Str as_text(Span<const u8> bytes) {
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

Result<void> Reader::read_exact(Span<u8> buffer) {
    while (!buffer.is_empty()) {
        auto count = read(buffer);
        if (!count)
            return count.error();
        if (*count == 0)
            return Error::unexpected_end();
        buffer = buffer.slice_from(*count);
    }
    return {};
}

Result<String> Reader::read_text() {
    String result;
    u8 buffer[8192];
    usize kept = 0;  // bytes at the start of the buffer: a character that is not complete
    for (;;) {
        auto count = read(Span(buffer).slice_from(kept));
        if (!count)
            return count.error();
        Span<const u8> data(buffer, kept + *count);
        usize valid = text::position_of_invalid(data).value_or(data.size());
        // A character may be cut off by the end of the buffer, but not by the end of the data.
        if (data.size() - valid >= 4 || (*count == 0 && valid != data.size()))
            return Error::invalid_text();
        result.append(as_text(data.slice(0, valid)));
        if (*count == 0)
            return result;
        kept = data.size() - valid;
        __builtin_memmove(buffer, buffer + valid, kept);
    }
}

Result<void> Writer::flush() {
    return {};
}

Result<void> Writer::write_all(Span<const u8> data) {
    while (!data.is_empty()) {
        auto count = write(data);
        if (!count)
            return count.error();
        data = data.slice_from(*count);
    }
    return {};
}

Result<usize> HandleReader::read(Span<u8> buffer) {
    auto result = sys::read(handle_, buffer);
    if (!result)
        return Error(result.error());
    return *result;
}

Result<usize> HandleWriter::write(Span<const u8> data) {
    auto result = sys::write(handle_, data);
    if (!result)
        return Error(result.error());
    return *result;
}

Result<usize> MemoryReader::read(Span<u8> buffer) {
    usize count = core::min(buffer.size(), rest_.size());
    if (count > 0)
        __builtin_memcpy(buffer.data(), rest_.data(), count);
    rest_ = rest_.slice_from(count);
    return count;
}

// Whether more bytes can make this a character.
static bool is_beginning(Span<const u8> bytes) {
    if (bytes.is_empty() || bytes.size() > 3 || bytes[0] < 0xc0)
        return false;
    const usize size = bytes[0] < 0xe0 ? 2 : bytes[0] < 0xf0 ? 3 : 4;
    if (bytes.size() >= size)
        return false;
    // What the second byte can be depends on the first, but always includes one of these.
    for (u8 next : {u8(0x80), u8(0xbf)}) {
        u8 whole[4] = {next, next, next, next};
        __builtin_memcpy(whole, bytes.data(), bytes.size());
        if (!text::position_of_invalid(Span<const u8>(whole, size)))
            return true;
    }
    return false;
}

Result<usize> StringWriter::write(Span<const u8> data) {
    Span<const u8> rest = data;
    while (begun_size_ > 0 && !rest.is_empty()) {
        begun_[begun_size_++] = rest[0];
        rest = rest.slice_from(1);
        const Span<const u8> begun(begun_, begun_size_);
        if (is_beginning(begun))
            continue;
        begun_size_ = 0;
        if (text::position_of_invalid(begun))
            return Error::invalid_text();
        string_.append(as_text(begun));
    }
    const usize size = text::position_of_invalid(rest).value_or(rest.size());
    const Span<const u8> end = rest.slice_from(size);
    if (!end.is_empty()) {
        if (!is_beginning(end))
            return Error::invalid_text();
        __builtin_memcpy(begun_, end.data(), end.size());
        begun_size_ = end.size();
    }
    string_.append(as_text(rest.slice(0, size)));
    return data.size();
}

Result<void> StringWriter::flush() {
    if (core::exchange(begun_size_, 0) > 0)
        return Error::invalid_text();
    return {};
}

}  // namespace io
