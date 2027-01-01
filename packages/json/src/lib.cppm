// Package `json`: reads the format JSON (RFC 8259).
//
//     auto root = json::parse(text);
//     if (!root)
//         return root.error();
//     for (const json::Value& user : root->find("users")->items)
//         io::println("{}", user.find("name")->string);
export module json;

import core;
import collections;
import text;

export namespace json {

using collections::Vec;
using core::Option, core::Str, core::usize;
using text::String;

enum class Kind : core::u8 { null, boolean, number, string, array, object };

struct Value {
    Kind kind = Kind::null;
    // Only the one for the kind is used.
    bool boolean = false;
    // A string, or a number as it was written. `text::parse` reads it as the type that is needed.
    String string{};
    Vec<Value> items{};    // of an array
    Vec<Value> members{};  // of an object, in the order of the text
    String key{};          // if it is a member of an object

    // The first member of an object with this key.
    Option<const Value&> find(Str key) const;
};

struct Error {
    String description;
    usize position;  // in bytes from the start
    Str message() const { return description; }
    Error clone() const { return {description.clone(), position}; }
};

// Reads one value. At most 64 arrays and objects may be inside each other.
core::Result<Value, Error> parse(Str text);

// The text in double quotes, as it must be written in JSON.
String quote(Str text);

}  // namespace json
