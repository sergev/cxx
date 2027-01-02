module x509;

import core;
import collections;
import text;

namespace x509 {

static core::i32 value_of(char c) {
    return c >= 'A' && c <= 'Z'   ? c - 'A'
           : c >= 'a' && c <= 'z' ? c - 'a' + 26
           : c >= '0' && c <= '9' ? c - '0' + 52
           : c == '+'             ? 62
           : c == '/'             ? 63
                                  : -1;
}

static Result<Vec<u8>> decode_base64(Str text) {
    Vec<u8> result;
    result.reserve(text.size());  // a key must not be left in memory that was too small
    u32 collected = 0;
    usize digits = 0, padding = 0;
    for (char c : text) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
            continue;
        if (c == '=') {
            padding++;
            continue;
        }
        const core::i32 value = value_of(c);
        if (value < 0 || padding > 0)
            return Error(ErrorKind::malformed);
        collected = collected << 6 | static_cast<u32>(value);
        if (digits++ % 4 != 0)
            result.push(static_cast<u8>(collected >> (6 - 2 * ((digits - 1) % 4))));
    }
    if (digits % 4 == 1 || padding > 2 || (digits + padding) % 4 != 0)
        return Error(ErrorKind::malformed);
    return result;
}

static Result<Vec<Vec<u8>>> decode(Span<const u8> file, Str label, bool skips_bad) {
    const text::String begin = text::concat("-----BEGIN ", label, "-----");
    const text::String end = text::concat("-----END ", label, "-----");
    Str rest(reinterpret_cast<const char*>(file.data()), file.size());
    Vec<Vec<u8>> result;
    while (auto start = text::position_of(rest, begin)) {
        rest = rest.slice_from(*start + begin.size());
        auto size = text::position_of(rest, end);
        if (!size)
            return Error(ErrorKind::malformed);
        auto data = decode_base64(rest.slice(0, *size));
        if (!data && skips_bad)
            continue;  // right after its start: if its end is missing, this was the end of the next
        if (!data)
            return data.error();
        result.push(*core::move(data));
        rest = rest.slice_from(*size + end.size());
    }
    return result;
}

Result<Vec<Vec<u8>>> decode_pem(Span<const u8> file, Str label) {
    return decode(file, label, false);
}

Result<Vec<Vec<u8>>> decode_good_pem(Span<const u8> file, Str label) {
    return decode(file, label, true);
}

}  // namespace x509
