// What to download.
export module fetch:job;

import core;
import collections;
import text;

using collections::Vec;
using core::Option;
using core::Span;
using core::Str;
using core::u64;
using core::u8;
using core::usize;
using text::String;

export namespace fetch {

struct Job {
    String address{};
    String file{};      // the name in the directory
    String checksum{};  // SHA-256 as 64 small hexadecimal digits, or empty
};

// The name for the file of an address: the last part of its path, with %20 and so on decoded.
// "index.html" if there is none, or if it would not be a good name.
String file_name_of(Str address);

// Whether it looks like a SHA-256.
bool is_checksum(Str text);

// Reads a list with one file in each line: the address, and maybe a checksum and a name, in any
// order. `#` starts a comment.
core::Result<Vec<Job>, String> parse_list(Str content);

// Finds names that occur twice, since the files would replace each other.
Option<String> find_conflict(const Vec<Job>& jobs);

String to_hex(Span<const u8> bytes);

// "1.5 MB"
String format_size(u64 size);
// At most so many characters, without the start of a longer name: "…/file.zip"
String shorten(Str name, usize width);

}  // namespace fetch
