module net;

import core;
import fmt;
import sys;
import text;

sys::SocketAddress to_sys(const net::SocketAddress& address) {
    sys::SocketAddress result;
    result.is_ipv6 = address.ip.is_ipv6();
    auto bytes = address.ip.bytes();
    __builtin_memcpy(result.ip, bytes.data(), bytes.size());
    result.port = address.port;
    result.scope = address.scope;
    return result;
}

net::SocketAddress from_sys(const sys::SocketAddress& address) {
    const core::u8* b = address.ip;
    auto part = [&](int i) { return static_cast<core::u16>(b[2 * i] << 8 | b[2 * i + 1]); };
    auto ip = address.is_ipv6 ? net::IpAddress::v6(part(0), part(1), part(2), part(3), part(4),
                                                   part(5), part(6), part(7))
                              : net::IpAddress::v4(b[0], b[1], b[2], b[3]);
    return {ip, address.port, address.scope};
}

namespace net {

using text::ParseError, text::ParseErrorKind;

static constexpr ParseError invalid{ParseErrorKind::invalid};

core::Result<IpAddress, ParseError> IpAddress::parse(Str text) {
    if (text.is_empty())
        return ParseError{ParseErrorKind::empty};
    auto address = sys::parse_address(text);
    if (!address)
        return invalid;
    return from_sys(*address).ip;
}

bool IpAddress::is_private() const {
    if (is_ipv6_)
        return (bytes_[0] & 0xfe) == 0xfc;
    return bytes_[0] == 10 || (bytes_[0] == 172 && (bytes_[1] & 0xf0) == 16) ||
           (bytes_[0] == 192 && bytes_[1] == 168);
}

void format_to(fmt::Formatter& out, const IpAddress& address) {
    auto b = address.bytes();
    if (address.is_ipv4()) {
        out.print("{}.{}.{}.{}", b[0], b[1], b[2], b[3]);
        return;
    }
    // IPv4 addresses inside IPv6 are easier to read in their own form.
    bool is_mapped = b[10] == 0xff && b[11] == 0xff;
    for (usize i = 0; i < 10; i++)
        is_mapped = is_mapped && b[i] == 0;
    if (is_mapped) {
        out.print("::ffff:{}.{}.{}.{}", b[12], b[13], b[14], b[15]);
        return;
    }
    auto part = [&](usize i) { return static_cast<u32>(b[2 * i] << 8 | b[2 * i + 1]); };
    // "::" stands for the longest row of zeros, if there are at least two.
    usize gap = 8, gap_size = 1;
    for (usize i = 0; i < 8; i++) {
        usize size = 0;
        while (i + size < 8 && part(i + size) == 0)
            size++;
        if (size > gap_size) {
            gap = i;
            gap_size = size;
        }
    }
    for (usize i = 0; i < 8; i++) {
        if (i == gap) {
            out.write("::");
            i += gap_size - 1;
            continue;
        }
        if (i > 0 && i != gap + gap_size)
            out.write(":");
        out.print("{:x}", part(i));
    }
}

void hash_to(core::Hasher& hasher, const IpAddress& address) { hasher.add_bytes(address.bytes()); }

core::Result<SocketAddress, ParseError> SocketAddress::parse(Str text) {
    if (text.is_empty())
        return ParseError{ParseErrorKind::empty};
    auto colon = text::last_position_of(text, ":");
    if (!colon)
        return invalid;
    Str digits = text.slice_from(*colon + 1);
    Str ip = text.slice(0, *colon);
    u32 scope = 0;
    auto inside = text::strip_prefix(ip, "[").and_then([](Str s) { return text::strip_suffix(s, "]"); });
    if (inside) {
        ip = *inside;
        if (auto halves = text::split_once(ip, "%")) {
            auto number = text::parse<u32>(halves->after);
            if (!number)
                return number.error();
            scope = *number;
            ip = halves->before;
        }
    }
    auto address = IpAddress::parse(ip);
    auto port = text::parse<u16>(digits);
    if (!address)
        return address.error();
    if (!port)
        return port.error();
    if (text::starts_with(digits, "+") || address->is_ipv6() != bool(inside))
        return invalid;
    return SocketAddress{*address, *port, scope};
}

void format_to(fmt::Formatter& out, const SocketAddress& address) {
    if (address.ip.is_ipv4())
        out.print("{}:{}", address.ip, address.port);
    else if (address.scope == 0)
        out.print("[{}]:{}", address.ip, address.port);
    else
        out.print("[{}%{}]:{}", address.ip, address.scope, address.port);
}

void hash_to(core::Hasher& hasher, const SocketAddress& address) {
    hasher.add(address.ip).add(address.port).add(address.scope);
}

}  // namespace net
