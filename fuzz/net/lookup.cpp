// Every host has one address. This and tcp.cpp replace the files of `net`, so that `http` can be
// tested without a network.
module net;

import core;
import collections;
import io;

io::Result<net::Vec<net::IpAddress>> net::lookup(Str) {
    Vec<IpAddress> result;
    result.push(IpAddress::local_v4());
    return result;
}
