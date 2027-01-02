// The file with all changes. Each line is one:
//
//     S <expires> <key> <value>       the time is in nanoseconds since 1970, or 0
//     D <key>
//
// `%`, spaces in keys and line ends are written as %25 and so on.
export module store:journal;

import core;
import fs;
import io;
import text;
import time;
import :table;

export namespace store {

class Journal {
public:
    // Reads the file into the table, if there is one, and opens it for more. A last line without an
    // end is what a crash has left, and is removed.
    static core::Result<Journal, String> open(Str path, Table& table);

    io::Result<void> set(Str key, Str value, Option<Timestamp> expires);
    io::Result<void> remove(Str key);
    // Writes a new file with only the present values.
    io::Result<void> compact(const Table& table);

    // How many lines there are.
    usize size() const { return size_; }

private:
    Journal(fs::File file, String path, usize size)
        : file_(core::move(file)), path_(core::move(path)), size_(size) {}
    io::Result<void> write(Str line);

    fs::File file_;
    String path_;
    usize size_;
};

// Encodes and decodes what may be in the way.
String encode(Str text);
Option<String> decode(Str text);

}  // namespace store
