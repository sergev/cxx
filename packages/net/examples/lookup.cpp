// Prints the addresses of computers: cxx run --example lookup -- example.com
import core;
import env;
import io;
import net;

static bool show(core::Str host) {
    auto addresses = net::lookup(host);
    if (!addresses) {
        io::println("{}: {}", host, addresses.error());
        return false;
    }
    io::print("{}:", host);
    for (net::IpAddress address : *addresses)
        io::print(" {}", address);
    io::println();
    return true;
}

int main() {
    bool ok = true;
    for (core::Str host : env::arguments())
        ok = show(host) && ok;
    if (env::arguments().is_empty())
        ok = show("localhost");
    return ok ? 0 : 1;
}
