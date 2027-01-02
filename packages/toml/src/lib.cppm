// Package `toml`: reads configuration files in the format TOML 1.1.
//
//     auto root = toml::parse(text);
//     if (!root)
//         io::eprintln("settings.toml:{}: {}", root.error().line, root.error());
//     if (auto name = root->find("name"); name && name->kind == toml::Kind::string)
//         io::println("{}", name->string);
//
// At most 32 tables and arrays can be inside each other.
export module toml;

import core;
import collections;
import text;
import time;

export namespace toml {

using collections::Vec;
using core::f64, core::i32, core::i64, core::Option, core::Str;
using text::String;
using time::Date, time::TimeOfDay;

enum class Kind : core::u8 {
    string,
    integer,
    floating,
    boolean,
    date_time,        // with a difference from UTC: a moment in history
    local_date_time,  // without one: the same date and time everywhere
    date,
    time,
    array,
    table,
};

// For messages: "a string", "an integer", ...
Str name(Kind kind);

struct Value {
    Kind kind = Kind::table;
    i32 line = 0;  // where it starts, from 1
    String key{};  // if it is a member of a table
    // Only those for the kind are used.
    String string{};
    i64 integer = 0;
    f64 floating = 0;
    bool boolean = false;
    Date date = *Date::make(1970, 1, 1);
    TimeOfDay time{};
    i32 offset_minutes = 0;  // of a `date_time`, positive east of Greenwich
    Vec<Value> items{};    // of an array
    Vec<Value> members{};  // of a table, in the order of the file

    // How the value was written, which decides whether a later header may add to it.
    enum class Origin : core::u8 {
        value,     // after '=', so it is complete
        header,    // [a]: may get subtables, but not a second [a]
        implicit,  // the `a` of [a.b]: may still get its own [a]
        dotted,    // the `a` of a.b = 1: may get more such lines, but not an [a]
        list,      // the array made by [[a]]
    } origin = Origin::value;

    // The member of a table with this key.
    Option<const Value&> find(Str key) const;
    Option<Value&> find(Str key);
};

struct Error {
    String description;
    i32 line;
    Str message() const { return description; }
    Error clone() const { return {description.clone(), line}; }
};

// Returns the table that contains everything.
core::Result<Value, Error> parse(Str text);

// The text in double quotes, as it must be written in a file.
String quote(Str text);

}  // namespace toml
