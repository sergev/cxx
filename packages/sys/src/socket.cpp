module sys;

import core;
import :system;

namespace sys {

// A decimal number up to `max`, without leading zeros, at the start of the text. Returns -1 if it
// is not there.
static i32 take_decimal(Str& text, i32 max) {
    i32 value = 0;
    usize size = 0;
    for (; size < text.size() && text[size] >= '0' && text[size] <= '9'; size++) {
        value = value * 10 + (text[size] - '0');
        if (value > max || (size > 0 && text[0] == '0'))
            return -1;
    }
    text = text.slice_from(size);
    return size == 0 ? -1 : value;
}

static i32 hex_digit(char c) {
    return c >= '0' && c <= '9'   ? c - '0'
           : c >= 'a' && c <= 'f' ? c - 'a' + 10
           : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                  : -1;
}

static bool parse_ipv4(Str text, u8* bytes) {
    for (int i = 0; i < 4; i++) {
        if (i > 0) {
            if (text.is_empty() || text[0] != '.')
                return false;
            text = text.slice_from(1);
        }
        i32 value = take_decimal(text, 255);
        if (value < 0)
            return false;
        bytes[i] = static_cast<u8>(value);
    }
    return text.is_empty();
}

static bool parse_ipv6(Str text, u8* bytes) {
    usize size = 0;       // bytes so far
    usize gap = 17;       // where "::" is
    if (text.size() >= 2 && text[0] == ':' && text[1] == ':') {
        gap = 0;
        text = text.slice_from(2);
    }
    while (!text.is_empty()) {
        if (size == 16)
            return false;
        u32 value = 0;
        usize digits = 0;
        for (; digits < text.size() && hex_digit(text[digits]) >= 0; digits++)
            value = digits < 4 ? value * 16 + static_cast<u32>(hex_digit(text[digits])) : value;
        if (digits < text.size() && text[digits] == '.') {
            // The last part may look like IPv4.
            if (size > 12 || !parse_ipv4(text, bytes + size))
                return false;
            size += 4;
            break;
        }
        if (digits == 0 || digits > 4)
            return false;
        bytes[size++] = static_cast<u8>(value >> 8);
        bytes[size++] = static_cast<u8>(value);
        text = text.slice_from(digits);
        if (text.is_empty())
            break;
        if (text[0] != ':' || text.size() == 1)
            return false;
        text = text.slice_from(1);
        if (text[0] == ':') {
            if (gap != 17)
                return false;
            gap = size;
            text = text.slice_from(1);
        }
    }
    if (gap == 17)
        return size == 16;
    if (size == 16)
        return false;  // "::" stands for at least one part
    usize tail = size - gap;
    for (usize i = 1; i <= tail; i++) {
        bytes[16 - i] = bytes[size - i];
        if (16 - tail > size - i)
            bytes[size - i] = 0;
    }
    for (usize i = gap; i < 16 - tail; i++)
        bytes[i] = 0;
    return true;
}

Option<SocketAddress> parse_address(Str text) {
    SocketAddress result;
    if (parse_ipv4(text, result.ip))
        return result;
    result = {};
    result.is_ipv6 = true;
    if (parse_ipv6(text, result.ip))
        return result;
    return core::none;
}

Result<void> connect(Handle socket, const SocketAddress& address, i64 timeout) {
    // Without waiting in the call itself, both a limit and interruptions are simple.
    if (auto r = set_nonblocking(socket, true); !r)
        return r.error();
    auto result = start_connecting(socket, address);
    if (!result && result.error() == ErrorKind::would_block) {
        PollItem items[] = {{socket, false, true}};
        auto ready = poll(items, timeout);
        if (!ready)
            return ready.error();
        result = *ready ? take_socket_error(socket) : Error(ErrorKind::timed_out);
    }
    if (auto r = set_nonblocking(socket, false); !r)
        return r.error();
    return result;
}

}  // namespace sys
