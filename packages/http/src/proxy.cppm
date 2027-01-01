// Nothing here is exported. Programs in between, which large networks have.
export module http:proxy;

import core;
import text;
import :error;
import :url;

using core::Option, core::Str, core::u16, core::usize;
using text::String;

struct Proxy {
    String host;
    u16 port;
    String authorization;  // the value of the header, or ""
};

// What the environment says about this address.
http::Result<Option<Proxy>> find_proxy(const http::Url& url);

// Two parts of it, for tests: reading the value of a variable, and whether no_proxy has the host.
http::Result<Proxy> parse_proxy(Str text);
bool is_excluded(Str list, Str host);
