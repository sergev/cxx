module http;

import core;
import collections;
import env;
import fmt;
import sys;
import text;
import x509;

using core::Span, core::u32, core::u8;
using http::ErrorKind, http::Url;

static String encode_base64(Str text) {
    constexpr Str digits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    String result;
    for (usize i = 0; i < text.size(); i += 3) {
        const usize count = core::min(text.size() - i, 3);
        u32 bits = 0;
        for (usize k = 0; k < 3; k++)
            bits = bits << 8 | (k < count ? static_cast<u8>(text[i + k]) : 0);
        for (usize k = 0; k < 4; k++)
            result.push(k <= count ? digits[bits >> (18 - 6 * k) & 63] : '=');
    }
    return result;
}

// Replaces "%40" by "@" and so on. Appends bytes, since the result can be anything.
static void unescape(Str text, collections::Vec<char>& result) {
    for (usize i = 0; i < text.size(); i++) {
        if (text[i] == '%' && i + 2 < text.size()) {
            if (auto value = parse_number(text.slice(i + 1, i + 3), 16)) {
                result.push(static_cast<char>(*value));
                i += 2;
                continue;
            }
        }
        result.push(text[i]);
    }
}

http::Result<Proxy> parse_proxy(Str text) {
    auto wrong = [](Str reason) {  // without the text, which can contain a password
        return http::Error{ErrorKind::proxy,
                           text::concat("the address of the proxy in the environment ", reason)};
    };
    Str rest = text;
    if (auto parts = text::split_once(text, "://")) {
        if (parts->before != "http")
            return wrong("does not start with 'http://', and other kinds are not supported");
        rest = parts->after;
    }
    String authorization;
    if (auto at = text::last_position_of(rest, "@")) {
        auto user = text::split_once(rest.slice(0, *at), ":");
        collections::Vec<char> name;
        unescape(user ? user->before : rest.slice(0, *at), name);
        name.push(':');
        if (user)
            unescape(user->after, name);
        authorization = text::concat("Basic ", encode_base64({name.data(), name.size()}));
        rest = rest.slice_from(*at + 1);
    }
    // The usual port is the one that curl uses.
    Str host_and_port = rest.slice(0, text::position_of(rest, "/").value_or(rest.size()));
    const bool has_port = text::last_position_of(host_and_port, ":").value_or(0) >
                          text::last_position_of(host_and_port, "]").value_or(0);
    auto url = Url::parse(text::concat("http://", host_and_port, has_port ? Str() : Str(":1080")));
    if (!url)
        return wrong("is not valid");
    return Proxy{core::move(url->host), url->port, core::move(authorization)};
}

static bool is_same_name(Str a, Str b) {
    return x509::is_same_ignoring_case(core::bytes_of(a), core::bytes_of(b));
}

bool is_excluded(Str list, Str host) {
    while (!list.is_empty()) {
        usize end = 0;
        while (end < list.size() && list[end] != ',' && list[end] != ' ')
            end++;
        Str entry = list.slice(0, end);
        list = list.slice_from(core::min(end + 1, list.size()));
        if (entry == "*")
            return true;
        if (text::starts_with(entry, "."))
            entry = entry.slice_from(1);
        if (entry.is_empty())
            continue;
        if (is_same_name(entry, host))
            return true;
        // A part of an IP address means nothing.
        if (!sys::parse_address(host) && host.size() > entry.size() &&
            host[host.size() - entry.size() - 1] == '.' &&
            is_same_name(host.slice_from(host.size() - entry.size()), entry))
            return true;
    }
    return false;
}

http::Result<Option<Proxy>> find_proxy(const Url& url) {
    auto variable = [](std::initializer_list<Str> names) -> Option<Str> {
        for (Str name : names)
            if (auto value = env::variable(name); value && !value->is_empty())
                return value;
        return core::none;
    };
    // Not HTTP_PROXY: a web server sets it for the programs that it starts if a request has a header
    // `Proxy`. So anybody could choose it.
    auto text = url.is_secure ? variable({"https_proxy", "HTTPS_PROXY", "all_proxy", "ALL_PROXY"})
                              : variable({"http_proxy", "all_proxy", "ALL_PROXY"});
    if (!text)
        return Option<Proxy>();
    if (auto list = variable({"no_proxy", "NO_PROXY"}); list && is_excluded(*list, url.host))
        return Option<Proxy>();
    auto proxy = parse_proxy(*text);
    if (!proxy)
        return core::move(proxy).error();
    return Option<Proxy>(*core::move(proxy));
}
