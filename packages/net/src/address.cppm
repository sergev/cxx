// Addresses of computers and programs.
export module net:address;

import core;
import fmt;
import sys;
import text;

export namespace net {

using core::i64, core::Option, core::Span, core::Str, core::u16, core::u32, core::u8, core::usize;

// The address of a computer, in the old form with 4 bytes or the new one with 16.
class IpAddress {
public:
    static constexpr IpAddress v4(u8 a, u8 b, u8 c, u8 d) {
        IpAddress result;
        const u8 bytes[4] = {a, b, c, d};
        for (usize i = 0; i < 4; i++)
            result.bytes_[i] = bytes[i];
        return result;
    }
    // The 8 parts that are written between the colons.
    static constexpr IpAddress v6(u16 a, u16 b, u16 c, u16 d, u16 e, u16 f, u16 g, u16 h) {
        IpAddress result;
        result.is_ipv6_ = true;
        const u16 parts[8] = {a, b, c, d, e, f, g, h};
        for (usize i = 0; i < 8; i++) {
            result.bytes_[2 * i] = static_cast<u8>(parts[i] >> 8);
            result.bytes_[2 * i + 1] = static_cast<u8>(parts[i]);
        }
        return result;
    }
    // This computer, as it sees itself.
    static constexpr IpAddress local_v4() { return v4(127, 0, 0, 1); }
    static constexpr IpAddress local_v6() { return v6(0, 0, 0, 0, 0, 0, 0, 1); }
    // For listening: all addresses of this computer.
    static constexpr IpAddress any_v4() { return v4(0, 0, 0, 0); }
    static constexpr IpAddress any_v6() { return v6(0, 0, 0, 0, 0, 0, 0, 0); }

    // "192.0.2.1" or "2001:db8::1". For names, see `lookup`.
    static core::Result<IpAddress, text::ParseError> parse(Str text);

    constexpr bool is_ipv4() const { return !is_ipv6_; }
    constexpr bool is_ipv6() const { return is_ipv6_; }
    // 4 or 16 bytes.
    constexpr Span<const u8> bytes() const { return {bytes_, is_ipv6_ ? usize(16) : 4}; }

    // Whether it means this computer itself.
    constexpr bool is_local() const { return is_ipv6_ ? *this == local_v6() : bytes_[0] == 127; }
    // Whether it is "all addresses".
    constexpr bool is_any() const { return *this == any_v4() || *this == any_v6(); }
    // Whether it means a group of computers.
    constexpr bool is_multicast() const {
        return is_ipv6_ ? bytes_[0] == 0xff : (bytes_[0] & 0xf0) == 0xe0;
    }
    // Whether it is for networks that are not part of the Internet: the blocks of RFC 1918 and
    // RFC 4193.
    bool is_private() const;

    friend constexpr bool operator==(const IpAddress&, const IpAddress&) = default;
    // IPv4 comes first.
    friend constexpr core::Ordering operator<=>(const IpAddress& a, const IpAddress& b) {
        if (a.is_ipv6_ != b.is_ipv6_)
            return a.is_ipv6_ <=> b.is_ipv6_;
        for (usize i = 0; i < 16; i++)
            if (a.bytes_[i] != b.bytes_[i])
                return a.bytes_[i] <=> b.bytes_[i];
        return core::Ordering::equal;
    }

private:
    constexpr IpAddress() = default;
    u8 bytes_[16] = {};
    bool is_ipv6_ = false;
};

// As "192.0.2.1" or "2001:db8::1", in the shortest form (RFC 5952).
void format_to(fmt::Formatter& out, const IpAddress& address);
void hash_to(core::Hasher& hasher, const IpAddress& address);

// The address of a program: a computer and a port.
struct SocketAddress {
    IpAddress ip;
    u16 port;
    // The number of the network interface. Only for IPv6 addresses that start with fe80, which
    // need it.
    u32 scope = 0;

    // "192.0.2.1:80", "[2001:db8::1]:80" or "[fe80::1%2]:80".
    static core::Result<SocketAddress, text::ParseError> parse(Str text);

    friend constexpr bool operator==(const SocketAddress&, const SocketAddress&) = default;
};

// In the form that `parse` reads.
void format_to(fmt::Formatter& out, const SocketAddress& address);
void hash_to(core::Hasher& hasher, const SocketAddress& address);

}  // namespace net

// The same for the package `sys`.
sys::SocketAddress to_sys(const net::SocketAddress& address);
net::SocketAddress from_sys(const sys::SocketAddress& address);
