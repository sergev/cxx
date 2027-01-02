module site;

import core;
import algo;
import fmt;
import fs;
import http;
import io;
import text;

namespace site {

Str type_of(Str path) {
    struct Type {
        Str extension, name;
    };
    static constexpr Type types[] = {
        {"html", "text/html; charset=utf-8"},
        {"htm", "text/html; charset=utf-8"},
        {"css", "text/css; charset=utf-8"},
        {"js", "text/javascript; charset=utf-8"},
        {"mjs", "text/javascript; charset=utf-8"},
        {"json", "application/json"},
        {"xml", "application/xml"},
        {"txt", "text/plain; charset=utf-8"},
        {"md", "text/plain; charset=utf-8"},
        {"toml", "text/plain; charset=utf-8"},
        {"cpp", "text/plain; charset=utf-8"},
        {"cppm", "text/plain; charset=utf-8"},
        {"svg", "image/svg+xml"},
        {"png", "image/png"},
        {"jpg", "image/jpeg"},
        {"jpeg", "image/jpeg"},
        {"gif", "image/gif"},
        {"webp", "image/webp"},
        {"ico", "image/x-icon"},
        {"woff2", "font/woff2"},
        {"pdf", "application/pdf"},
        {"zip", "application/zip"},
        {"wasm", "application/wasm"},
        {"mp4", "video/mp4"},
        {"mp3", "audio/mpeg"},
    };
    if (auto extension = fs::extension(path))
        for (const Type& type : types)
            if (text::is_same_ignoring_ascii_case(type.extension, *extension))
                return type.name;
    return "application/octet-stream";
}

String escape_html(Str text) {
    String result;
    for (char c : text) {
        switch (c) {
        case '&': result.append("&amp;"); break;
        case '<': result.append("&lt;"); break;
        case '>': result.append("&gt;"); break;
        case '"': result.append("&quot;"); break;
        default: result.append(Str(&c, 1));
        }
    }
    return result;
}

io::Result<Files> Files::open(Str directory) {
    auto root = fs::real_path(directory);
    if (!root)
        return root.error();
    if (auto entries = fs::list(*root); !entries)  // for example, because it is a file
        return entries.error();
    return Files(*core::move(root));
}

void Files::answer(const http::ServerRequest& request, http::ServerResponse& response) const {
    auto not_found = [&] { (void)response.send_error(404); };
    if (request.method != "GET" && request.method != "HEAD") {
        response.set_header("Allow", "GET, HEAD");
        return (void)response.send_error(405);
    }
    String path = root_.clone(), address("/");
    for (Str part : text::split(request.path, "/")) {
        if (part.is_empty())
            continue;
        if (text::starts_with(part, "."))
            return not_found();
        path = fs::join(path, part);
        address.append(http::percent_encode(part));
        address.push('/');
    }
    // The server has refused "..", but a link can still lead to another place.
    auto real = fs::real_path(path);
    if (!real || (*real != root_ && !text::starts_with(*real, text::concat(root_, "/"))))
        return not_found();
    if (fs::is_file(*real) && !text::ends_with(request.path, "/"))
        return send_file(*real, request, response);
    if (!fs::is_directory(*real))
        return not_found();
    // Otherwise the links in the page would start at the wrong place.
    if (!text::ends_with(request.path, "/"))
        return (void)response.redirect(address, 308);
    String index = fs::join(*real, "index.html");
    if (fs::is_file(index))
        return send_file(index, request, response);
    send_list(*real, response);
}

void Files::send_file(Str path, const http::ServerRequest& request,
                      http::ServerResponse& response) const {
    auto file = fs::File::open(path);
    if (!file)
        return (void)response.send_error(file.error().is(io::ErrorKind::permission_denied) ? 403 : 404);
    auto metadata = file->metadata();
    if (!metadata)
        return (void)response.send_error(500);
    String modified = http::date_text(metadata->modified);
    response.set_header("Last-Modified", modified);
    response.set_header("X-Content-Type-Options", "nosniff");
    if (request.header("If-Modified-Since").value_or("") == modified) {
        response.status = 304;  // the browser has it already
        return;
    }
    io::Writer& out = response.start(type_of(path), metadata->size);
    core::u8 buffer[65536];
    for (core::u64 rest = request.method == "HEAD" ? 0 : metadata->size; rest > 0;) {
        core::usize wanted = static_cast<core::usize>(core::min(rest, core::u64(sizeof buffer)));
        auto count = file->read(core::Span<core::u8>(buffer, wanted));
        // If the file has become shorter, the client sees that something is missing.
        if (!count || *count == 0 || !out.write_all(core::Span<const core::u8>(buffer, *count)))
            return response.cancel();
        rest -= *count;
    }
}

void Files::send_list(Str path, http::ServerResponse& response) const {
    auto entries = fs::list(path);
    if (!entries)
        return (void)response.send_error(403);
    String name = escape_html(path == root_ ? Str("/") : path.slice_from(root_.size()));
    String page = fmt::format("<!DOCTYPE html>\n<meta charset=\"utf-8\">\n<title>{}</title>\n<h1>{}</h1>\n<ul>\n",
                              name, name);
    if (path != root_)
        page.append("<li><a href=\"../\">../</a>\n");
    for (const fs::Entry& entry : *entries) {
        if (text::starts_with(entry.name, "."))
            continue;
        Str end = entry.kind == fs::FileKind::directory ? Str("/") : Str();
        fmt::append(page, "<li><a href=\"{}{}\">{}{}</a>\n", http::percent_encode(entry.name), end,
                    escape_html(entry.name), end);
    }
    page.append("</ul>\n");
    (void)response.send("text/html; charset=utf-8", page);
}

}  // namespace site
