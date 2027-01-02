module http;

import core;
import collections;
import text;

using http::Response;

Option<usize> find_end_of_head(Span<const u8> data, usize& checked) {
    for (usize i = checked; i + 4 <= data.size(); i++)
        if (data[i] == '\r' && data[i + 1] == '\n' && data[i + 2] == '\r' && data[i + 3] == '\n')
            return i + 4;
    checked = data.size() < 3 ? 0 : data.size() - 3;
    return core::none;
}

// Everything except letters, digits and signs of ASCII must be written as %20 and so on.
static bool is_visible(Str text) {
    for (char c : text)
        if (c <= ' ' || c > '~')
            return false;
    return !text.is_empty();
}

// Nothing if it could lead out of a directory with files, or has characters that nobody needs.
static Option<String> decode_path(Str path) {
    auto decoded = http::percent_decode(path);
    if (!decoded)
        return core::none;
    for (char c : decoded->as_str())
        if (static_cast<u8>(c) < ' ' || c == 0x7f)
            return core::none;
    for (Str part : text::split(*decoded, "/"))
        if (part == "." || part == "..")
            return core::none;
    return decoded;
}

// Finds the path and perhaps the host. Returns whether it is valid.
static bool parse_target(Incoming& head) {
    Str target = head.target;
    if (!is_visible(target) || text::contains(target, "#"))
        return false;
    if (target == "*" && head.method == "OPTIONS") {
        head.path = String(target);
        return true;
    }
    if (!text::starts_with(target, "/")) {  // the form for proxies, which servers must know too
        auto parts = text::split_once(target, "://");
        if (!parts || (!is_same(parts->before, "http") && !is_same(parts->before, "https")))
            return false;
        usize end = parts->after.size();
        for (Str sign : {Str("/"), Str("?")})
            if (auto position = text::position_of(parts->after, sign))
                end = core::min(end, *position);
        if (end == 0)
            return false;
        head.host = String(parts->after.slice(0, end));
        target = parts->after.slice_from(end);
    }
    Str path = text::split_once(target, "?").value_or({target, ""}).before;
    auto decoded = decode_path(path.is_empty() ? Str("/") : path);
    if (!decoded)
        return false;
    head.path = *core::move(decoded);
    return true;
}

core::Result<Incoming, u16> parse_head(Span<const u8> data) {
    constexpr u16 bad = 400;
    Incoming head;
    bool is_first = true, has_host = false, has_size = false;
    while (!data.is_empty()) {
        usize size = 0;
        while (size < data.size() && data[size] != '\r' && data[size] != '\n')
            size++;
        if (size + 2 > data.size() || data[size] != '\r' || data[size + 1] != '\n')
            return bad;
        String text = String::from_utf8_lossy(data.slice(0, size));
        Str line = text;
        data = data.slice_from(size + 2);
        if (is_first) {
            if (line.is_empty())
                return bad;
            is_first = false;
            auto method = text::split_once(line, " ");
            auto target = method ? text::split_once(method->after, " ") : core::none;
            if (!target || !is_token(method->before))
                return bad;
            Str version = target->after;
            if (version.size() != 8 || !text::starts_with(version, "HTTP/") || version[6] != '.' ||
                version[5] < '0' || version[5] > '9' || version[7] < '0' || version[7] > '9')
                return bad;
            if (version[5] != '1')
                return u16(505);
            head.is_11 = version[7] != '0';
            head.keeps_connection = head.is_11;
            head.method = String(method->before);
            head.target = String(target->before);
            if (head.method == "CONNECT")
                return u16(501);
            if (!parse_target(head))
                return bad;
            continue;
        }
        if (line.is_empty())
            break;
        // A space before the colon, or at the start of a line, is an old trick.
        auto header = text::split_once(line, ":");
        if (!header || !is_token(header->before))
            return bad;
        for (char c : header->after)
            if ((static_cast<u8>(c) < ' ' && c != '\t') || c == 0x7f)
                return bad;
        Str name = header->before, value = text::trim(header->after);
        if (is_same(name, "Host")) {
            if (has_host || (!value.is_empty() && !is_visible(value)))
                return bad;
            has_host = true;
            if (head.host.is_empty())
                head.host = String(value);
        } else if (is_same(name, "Content-Length")) {
            auto number = parse_number(value, 10);
            if (has_size || !number)
                return bad;
            has_size = true;
            head.size = *number;
        } else if (is_same(name, "Transfer-Encoding")) {
            if (head.is_chunked || !head.is_11)
                return bad;
            if (!is_same(value, "chunked"))
                return u16(501);
            head.is_chunked = true;
        } else if (is_same(name, "Connection")) {
            for (Str part : text::split(value, ",")) {
                if (is_same(text::trim(part), "close"))
                    head.keeps_connection = false;
                else if (is_same(text::trim(part), "keep-alive") && !head.is_11)
                    head.keeps_connection = true;
            }
        } else if (is_same(name, "Expect") && head.is_11) {
            if (!is_same(value, "100-continue"))
                return u16(417);
            head.expects_continue = true;
        }
        head.headers.push({String(name), String(value)});
    }
    if (is_first || (head.is_11 && !has_host) || (head.is_chunked && has_size))
        return bad;
    return head;
}

// ChunkDecoder

static int value_of_digit(u8 c) {
    return c >= '0' && c <= '9'   ? c - '0'
           : c >= 'a' && c <= 'f' ? c - 'a' + 10
           : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                  : -1;
}

ChunkDecoder::State ChunkDecoder::next(u8 byte) {
    using enum State;
    switch (state_) {
    case first_digit:
    case digits: {
        const int digit = value_of_digit(byte);
        if (digit >= 0) {
            if (rest_ > core::max_of<u64> / 32)
                return wrong;
            rest_ = rest_ * 16 + static_cast<u64>(digit);
            return digits;
        }
        if (state_ == first_digit)
            return wrong;
        return byte == '\r' ? end_of_size : byte == ';' || byte == ' ' || byte == '\t' ? extension : wrong;
    }
    case extension: return byte == '\r' ? end_of_size : byte == '\n' ? wrong : extension;
    case end_of_size: return byte != '\n' ? wrong : rest_ > 0 ? content : line;
    case after_content: return byte == '\r' ? end_of_content : wrong;
    case end_of_content: return byte == '\n' ? first_digit : wrong;
    // After the last piece there can be more headers, which nobody needs.
    case line: return byte == '\r' ? last_end : byte == '\n' ? wrong : in_line;
    case in_line: return byte == '\r' ? end_of_line : byte == '\n' ? wrong : in_line;
    case end_of_line: return byte == '\n' ? line : wrong;
    case last_end: return byte == '\n' ? end : wrong;
    default: return wrong;
    }
}

ChunkDecoder::Status ChunkDecoder::step(Span<const u8>& data, Span<u8>& space) {
    constexpr usize most_extra = 8192;
    for (;;) {
        if (state_ == State::end)
            return Status::end;
        if (state_ == State::wrong)
            return Status::wrong;
        if (data.is_empty())
            return Status::ok;
        if (state_ != State::content) {
            state_ = ++extra_ > most_extra ? State::wrong : next(data[0]);
            data = data.slice_from(1);
            continue;
        }
        const usize size = static_cast<usize>(
            core::min(rest_, static_cast<u64>(core::min(data.size(), space.size()))));
        if (size == 0)
            return Status::ok;
        __builtin_memcpy(space.data(), data.data(), size);
        data = data.slice_from(size);
        space = space.slice_from(size);
        rest_ -= size;
        extra_ = 0;
        if (rest_ == 0)
            state_ = State::after_content;
    }
}
