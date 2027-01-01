module net;

import core;
import collections;
import io;
import sys;

io::Result<collections::Vec<net::SocketAddress>> lookup_with_port(core::Str host, core::u16 port) {
    collections::Vec<net::SocketAddress> result;
    if (auto address = net::IpAddress::parse(host)) {
        result.push({*address, port});
        return result;
    }
    sys::SocketAddress found[32];
    auto count = sys::lookup_host(host, found);
    if (!count)
        return io::Error(count.error());
    for (sys::SocketAddress& address : core::Span(found).slice(0, *count)) {
        address.port = port;
        result.push(from_sys(address));
    }
    return result;
}

namespace net {

Result<Vec<IpAddress>> lookup(Str host) {
    auto found = lookup_with_port(host, 0);
    if (!found)
        return found.error();
    Vec<IpAddress> result;
    for (const SocketAddress& address : *found)
        result.push(address.ip);
    return result;
}

}  // namespace net
