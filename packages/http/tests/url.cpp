import core;
import http;
import test;
import text;

using core::Str;
using http::Url;

static test::Case good{"addresses", [] {
    struct {
        Str text, result;
    } cases[] = {
        {"http://example.com", "http://example.com/"},
        {"HTTPS://Example.com/a/b?c=d#e", "https://Example.com/a/b?c=d"},
        {"http://example.com:80/", "http://example.com/"},
        {"https://example.com:80/", "https://example.com:80/"},
        {"https://example.com:/", "https://example.com/"},
        {"http://example.com?a", "http://example.com/?a"},
        {"http://example.com#a@b", "http://example.com/"},
        {"http://[2001:db8::1]:81/x", "http://[2001:db8::1]:81/x"},
        {"http://127.0.0.1/a/./b/../c", "http://127.0.0.1/a/c"},
        {"http://x/../../a", "http://x/a"},
        {"http://x/a/..", "http://x/"},
        {"http://x/a//b/", "http://x/a//b/"},
        {"http://x/a b\xc3\xa9", "http://x/a%20b%C3%A9"},
        {"http://x/a?b/../c", "http://x/a?b/../c"},
    };
    for (auto& [address, result] : cases)
        test::equal(Url::parse(address)->to_string(), result);
    auto url = *Url::parse("https://[::1]:8443/x");
    test::equal(url.host, "::1");
    test::equal(url.port, 8443);
    test::equal(url.authority(), "[::1]:8443");
    test::check(url.is_secure);
}};

static test::Case bad{"wrong addresses", [] {
    for (Str address :
         {Str(""), Str("example.com"), Str("ftp://x/"), Str("http:/x"), Str("http://"), Str("http:///x"),
          Str("http://:80/"), Str("http://me@x/"), Str("http://me:pw@x/"), Str("http://x:0/"),
          Str("http://x:65536/"), Str("http://x:+1/"), Str("http://x:1a/"), Str("http://a b/"),
          Str("http://x\r\nHost: y/"), Str("http://x/\r\nA: b"), Str("http://x/\x7f"), Str("http://[::1/"),
          Str("http://[x]/"), Str("http://[127.0.0.1]/"), Str("http://[::1]x/"), Str("http://::1/"),
          Str("http://\xc3\xa9/"), Str("http://.x/")}) {
        auto url = Url::parse(address);
        if (url)
            test::fail(address);
        else
            test::check(url.error().kind == http::ErrorKind::invalid_url);
    }
}};

static test::Case relative{"relative addresses", [] {
    auto base = *Url::parse("https://x:81/a/b?c");
    struct {
        Str text, result;
    } cases[] = {
        {"d", "https://x:81/a/d"},         {"/d", "https://x:81/d"},
        {"../d", "https://x:81/d"},        {"?d", "https://x:81/a/b?d"},
        {"//y/d", "https://y/d"},          {"http://y/d", "http://y/d"},
        {"", "https://x:81/a/b?c"},        {"#d", "https://x:81/a/b?c"},
        {"d/e:f", "https://x:81/a/d/e:f"}, {"/d?http://y", "https://x:81/d?http://y"},
    };
    for (auto& [reference, result] : cases)
        test::equal(base.resolve(reference)->to_string(), result);
    test::check(!base.resolve("mailto:me"));
    test::check(!base.resolve("//"));
    test::check(!base.resolve("http://me@y/"));
}};

static test::Case percent{"percent_decode and percent_encode", [] {
    test::equal(*http::percent_decode("a%20b%C3%a9%2f+"), "a b\u00e9/+");
    test::equal(*http::percent_decode(""), "");
    for (Str wrong : {Str("%"), Str("a%2"), Str("%zz"), Str("%+1"), Str("%ff"), Str("%C3a")})
        test::check(!http::percent_decode(wrong));
    test::equal(http::percent_encode("a b\u00e9/~%"), "a%20b%C3%A9%2F~%25");
}};
