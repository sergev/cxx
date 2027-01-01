module http;

import core;
import collections;
import fmt;
import sys;
import text;

namespace http {

static Error wrong_address(Str address, Str reason) {
    return {ErrorKind::invalid_url, fmt::format("the address '{}' {}", address, reason)};
}

static bool is_name(Str host) {
    for (char c : host)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              c == '-' || c == '_' || c == '.'))
            return false;
    return !host.is_empty() && host.size() <= 255 && host[0] != '.';
}

static bool is_scheme(Str text, Str scheme) {
    if (text.size() != scheme.size())
        return false;
    for (usize i = 0; i < text.size(); i++)
        if ((text[i] | 32) != scheme[i])
            return false;
    return true;
}

// Spaces and bytes that are not ASCII are not allowed in a request, but servers use them.
static String escape(Str path) {
    String result;
    for (char c : path) {
        if (c > ' ' && c <= '~')
            result.push(c);
        else
            result.append(fmt::format("%{:02X}", static_cast<u8>(c)));
    }
    return result;
}

// Removes the parts "." and "..".
static String simplify(Str path) {
    auto end = text::position_of(path, "?");
    Str query = end ? path.slice_from(*end) : Str();
    if (end)
        path = path.slice(0, *end);
    String result;
    for (Str part : text::split(path.slice_from(1), "/")) {
        bool is_last = part.data() + part.size() == path.data() + path.size();
        if (part == "." || part == "..") {
            if (part == "..")
                result.truncate(text::last_position_of(result, "/").value_or(0));
            if (is_last)
                result.push('/');
        } else {
            result.push('/');
            result.append(part);
        }
    }
    result.append(query);
    return result;
}

Result<Url> Url::parse(Str address) {
    auto parts = text::split_once(address, "://");
    Url url;
    if (parts && is_scheme(parts->before, "https"))
        url.is_secure = true;
    else if (!parts || !is_scheme(parts->before, "http"))
        return wrong_address(address, "does not start with 'https://' or 'http://'");
    Str rest = parts->after;
    if (auto fragment = text::position_of(rest, "#"))
        rest = rest.slice(0, *fragment);
    for (char c : rest)
        if (static_cast<u8>(c) < ' ' || c == 0x7f)
            return wrong_address(escape(address), "contains a control character");
    usize end = 0;
    while (end < rest.size() && rest[end] != '/' && rest[end] != '?')
        end++;
    Str authority = rest.slice(0, end), path = rest.slice_from(end);
    if (text::contains(authority, "@"))
        return wrong_address(address, "contains a user name");

    Option<Str> port;
    if (text::starts_with(authority, "[")) {
        auto inner = text::split_once(authority.slice_from(1), "]");
        auto ip = inner ? sys::parse_address(inner->before) : core::none;
        if (!ip || !ip->is_ipv6 || (!inner->after.is_empty() && inner->after[0] != ':'))
            return wrong_address(address, "has no valid host");
        url.host = String(inner->before);
        if (!inner->after.is_empty())
            port = inner->after.slice_from(1);
    } else {
        auto halves = text::split_once(authority, ":");
        Str host = halves ? halves->before : authority;
        if (!is_name(host))
            return wrong_address(address, "has no valid host");
        url.host = String(host);
        if (halves)
            port = halves->after;
    }
    url.port = url.is_secure ? 443 : 80;
    if (port && !port->is_empty()) {
        auto number = parse_number(*port, 10);
        if (!number || *number == 0 || *number > 65535)
            return wrong_address(address, "has no valid port");
        url.port = static_cast<u16>(*number);
    }
    url.path = simplify(text::starts_with(path, "/") ? escape(path)
                                                     : text::concat("/", escape(path)));
    return url;
}

Result<Url> Url::resolve(Str reference) const {
    // A scheme ends with a `:` before all other separators.
    for (usize i = 0; i < reference.size(); i++) {
        char c = reference[i];
        if (c == ':' && i > 0)
            return parse(reference);
        if (c == '/' || c == '?' || c == '#' || c == ':')
            break;
    }
    String start = fmt::format("{}://", is_secure ? Str("https") : Str("http"));
    if (text::starts_with(reference, "//"))
        return parse(text::concat(start, reference.slice_from(2)));
    start.append(authority());
    if (text::starts_with(reference, "/"))
        return parse(text::concat(start, reference));
    Str own = path;
    auto query = text::position_of(own, "?");
    if (reference.is_empty() || reference[0] == '#')
        return clone();
    own = own.slice(0, query.value_or(own.size()));
    if (reference[0] != '?')
        own = own.slice(0, *text::last_position_of(own, "/") + 1);
    return parse(text::concat(start, own, reference));
}

String Url::authority() const {
    const bool has_brackets = text::contains(host, ":");
    String result = has_brackets ? text::concat("[", host, "]") : host.clone();
    if (port != (is_secure ? 443 : 80))
        result.append(fmt::format(":{}", port));
    return result;
}

String Url::to_string() const {
    return text::concat(is_secure ? Str("https://") : Str("http://"), authority(), path);
}

Option<String> percent_decode(Str text) {
    Vec<u8> bytes;
    for (usize i = 0; i < text.size(); i++) {
        u8 byte = static_cast<u8>(text[i]);
        if (byte == '%') {
            if (text.size() - i < 3 || !text::parse_hex(text.slice(i + 1, i + 3), Span(&byte, 1)))
                return core::none;
            i += 2;
        }
        bytes.push(byte);
    }
    // Only now: the bytes of a character are encoded one by one.
    auto decoded = text::as_utf8(bytes);
    return decoded ? Option<String>(String(*decoded)) : core::none;
}

String percent_encode(Str text) {
    String result;
    for (char c : text) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            text::contains("-._~", Str(&c, 1)))
            result.push(c);
        else
            fmt::append(result, "%{:02X}", static_cast<u8>(c));
    }
    return result;
}

}  // namespace http
