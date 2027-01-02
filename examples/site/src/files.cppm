// Finding files, and sending them.
export module site:files;

import core;
import http;
import io;
import text;

using core::Str;
using text::String;

export namespace site {

// The type of a file by the end of its name, such as "image/png".
Str type_of(Str path);
// Replaces the characters that mean something in HTML.
String escape_html(Str text);

// Sends the files below a directory. What starts with a dot, such as ".git", is never sent, nor is
// anything outside, to which a symbolic link leads.
class Files {
public:
    // Fails if there is no such directory.
    static io::Result<Files> open(Str directory);

    // Can be used by several threads at the same time.
    void answer(const http::ServerRequest& request, http::ServerResponse& response) const;

private:
    explicit Files(String root) : root_(core::move(root)) {}
    void send_file(Str path, const http::ServerRequest& request, http::ServerResponse& response) const;
    void send_list(Str path, http::ServerResponse& response) const;

    String root_;  // an absolute path without links
};

}  // namespace site
