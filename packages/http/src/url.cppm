// Addresses of files.
export module http:url;

import core;
import text;
import :error;

export namespace http {

// An address such as "https://example.com:8443/a/b?c". A user name is an error, and what comes after
// a `#` is left out.
struct Url {
    bool is_secure = false;  // https
    String host{};           // a name, or an IP address without brackets
    u16 port = 0;
    String path{};           // starts with `/`, and contains the part from the `?`

    static Result<Url> parse(Str text);
    // Another address, as it stands in a file with this one: "/c", "../c", "?c", "//host/c" or a
    // complete one.
    Result<Url> resolve(Str reference) const;

    // The host with brackets if it needs them, and with the port if it is not the usual one.
    String authority() const;
    String to_string() const;
    Url clone() const { return {is_secure, host.clone(), port, path.clone()}; }
};

}  // namespace http
