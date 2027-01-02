import core;
import fmt;
import fs;
import http;
import io;
import site;
import test;
import text;

using core::Str;
using text::String;

// The answer without the date.
static String get(const site::Files& files, Str path, Str method = "GET", Str more = "") {
    String request = fmt::format("{} {} HTTP/1.1\r\nHost: a\r\n{}\r\n", method, path, more);
    String output, result;
    io::MemoryReader reader(core::bytes_of(request));
    io::StringWriter writer(output);
    http::serve(reader, writer, [&](http::ServerRequest& request, http::ServerResponse& response) {
        files.answer(request, response);
    });
    for (Str line : text::lines(output)) {
        if (text::starts_with(line, "Date: "))
            continue;
        result.append(line);
        result.push('|');
    }
    return result;
}

static test::Case files{"files", [] {
    auto directory = *fs::TemporaryDirectory::create();
    *fs::make_directories(directory.join("site/a & b/c"));
    *fs::make_directories(directory.join("site/.git"));
    *fs::write_text(directory.join("site/.git/config"), "secret");
    *fs::write_text(directory.join("outside.txt"), "secret");
    *fs::write_text(directory.join("site/a & b/index.html"), "<p>");
    *fs::write_text(directory.join("site/a & b/c/x<y>.txt"), "hello");
    *fs::make_link("../outside.txt", directory.join("site/link.txt"));
    *fs::make_link("a & b/c", directory.join("site/inside"));
    auto files = *site::Files::open(directory.join("site"));

    String file = get(files, "/a%20%26%20b/c/x%3Cy%3E.txt");
    test::check(text::starts_with(file, "HTTP/1.1 200 OK|Content-Length: 5|Last-Modified: "));
    test::check(text::ends_with(file, "|Content-Type: text/plain; charset=utf-8||hello|"));
    test::check(text::ends_with(get(files, "/inside/x%3Cy%3E.txt"), "||hello|"));
    test::check(text::ends_with(get(files, "/a%20%26%20b/"), "text/html; charset=utf-8||<p>|"));
    test::check(text::contains(get(files, "/a%20%26%20b/", "HEAD"), "|Content-Length: 3|"));

    // The browser asks whether its copy is still good.
    Str date = text::split_once(text::split_once(file, "Last-Modified: ")->after, "|")->before;
    test::check(text::starts_with(get(files, "/inside/x%3Cy%3E.txt", "GET",
                                      fmt::format("If-Modified-Since: {}\r\n", date)),
                                  "HTTP/1.1 304 "));

    // Never to another server, even with many slashes
    test::check(text::contains(get(files, "//a%20%26%20b"), "HTTP/1.1 308 "));
    test::check(text::contains(get(files, "//a%20%26%20b"), "|Location: /a%20%26%20b/|"));
    String list = get(files, "/");
    test::check(text::contains(list, "<a href=\"a%20%26%20b/\">a &amp; b/</a>"));
    test::check(!text::contains(list, ".git") && !text::contains(list, "../"));
    test::check(text::contains(get(files, "/inside/"),
                               "<a href=\"x%3Cy%3E.txt\">x&lt;y&gt;.txt</a>"));

    for (Str path : {Str("/.git/config"), Str("/.git/"), Str("/link.txt"), Str("/nothing"),
                     Str("/inside/x%3Cy%3E.txt/")})
        test::check(text::starts_with(get(files, path), "HTTP/1.1 404 "));
    test::check(text::starts_with(get(files, "/../outside.txt"), "HTTP/1.1 400 "));
    test::check(text::contains(get(files, "/", "DELETE"), "405 Method Not Allowed|"));
    test::check(text::contains(get(files, "/", "DELETE"), "|Allow: GET, HEAD|"));
    test::check(!site::Files::open(directory.join("outside.txt")));
    test::check(!site::Files::open(directory.join("nothing")));
}};

static test::Case types{"types", [] {
    test::equal(site::type_of("/a.b/c.PNG"), "image/png");
    test::equal(site::type_of("/a.png/c"), "application/octet-stream");
}};
