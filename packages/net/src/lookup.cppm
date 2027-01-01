// Names of computers.
export module net:lookup;

import core;
import collections;
import io;
import :address;

export namespace net {

using collections::Vec;
using io::Result;

// Finds the addresses of a computer by its name, such as "example.com". Also accepts an address
// as text. The result is not empty; the address that should be tried first comes first.
//
// Fails with "host not found" if there is no such name, and "timed out" if nobody answers, which
// may take several seconds. On Linux, this reads /etc/hosts and asks the servers in
// /etc/resolv.conf, and no others.
Result<Vec<IpAddress>> lookup(Str host);

}  // namespace net

// The same with everything that is needed for a connection.
io::Result<collections::Vec<net::SocketAddress>> lookup_with_port(core::Str host, core::u16 port);
