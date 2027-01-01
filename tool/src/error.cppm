// What every file of the tool uses: errors, and the names of the library.
export module cxx:error;

import core;
import collections;
import text;

export namespace cxx {

using collections::Deque, collections::Map, collections::Set, collections::Vec;
using core::i32, core::i64, core::Option, core::Span, core::Str, core::u8, core::usize;
using text::String;

// How every operation that can fail reports it. The format of messages is described in
// docs/tool.md.
struct Error {
    String message;
    String file;   // empty if the error is not about a file
    i32 line;      // 0 if unknown
    String note;   // extra advice, may be empty

    Error(String message, Str file = "", i32 line = 0, Str note = "")
        : message(core::move(message)), file(file), line(line), note(note) {}
    Error(Str message, Str file = "", i32 line = 0, Str note = "")
        : Error(String(message), file, line, note) {}
    // Errors are rare, so they may be copied, which makes it simple to pass them on.
    Error(const Error& other) : Error(other.message.as_str(), other.file, other.line, other.note) {}
    Error(Error&&) = default;
    Error& operator=(Error&&) = default;
    Error& operator=(const Error& other) { return *this = Error(other); }
};

template <class T> using Result = core::Result<T, Error>;

// A list of strings from texts.
inline Vec<String> strings(std::initializer_list<Str> texts) {
    Vec<String> result;
    for (Str text : texts)
        result.emplace(text);
    return result;
}
inline void append(Vec<String>& list, std::initializer_list<Str> texts) {
    list.append(strings(texts));
}

}  // namespace cxx
