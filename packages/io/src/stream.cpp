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

Result<usize> StringWriter::write(Span<const u8> data) {
    if (text::position_of_invalid(data))
        return Error::invalid_text();
    string_.append(as_text(data));
    return data.size();
}

}  // namespace io
