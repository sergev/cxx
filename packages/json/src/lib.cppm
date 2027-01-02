// Package `json`: reads and writes the format JSON (RFC 8259).
//
//     auto root = json::parse(text);
//     if (!root)
//         return root.error();
//     for (const json::Value& user : root->find("users")->items)
//         io::println("{}", user.find("name")->string);
//
//     json::Value user;
//     user.set("name", "Ann");
//     user.set("age", 31);
//     io::println("{}", user);  // {"name": "Ann", "age": 31}
export module json;

import core;
import collections;
import fmt;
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

    // A value made of null (`core::none`), a bool, a number, a text, an Option or a list of these,
    // such as Vec<String>. Panics if a number is infinite or NaN, which JSON does not have.
    template <class T> static Value make(T&& value);

    // The next functions turn null into an object or an array. They panic if it is something else.
    //
    // The first member with this key. Adds one that is null if there is none.
    Value& find_or_insert(Str key);
    // Sets a member, in its old place if it is there, and returns it. Takes what `make` takes, or a
    // Value.
    template <class T> Value& set(Str key, T&& value) {
        return set_value(key, make(core::forward<T>(value)));
    }
    // Adds an item at the end of an array, and returns it.
    template <class T> Value& push(T&& value) { return push_value(make(core::forward<T>(value))); }

    // Removes all members with this key. Returns whether there was one.
    bool remove(Str key);

    Value clone() const;

    // The value as JSON with a line for each member and item, and a newline at the end. This is for
    // files that people read. `{}` of the package `fmt` gives one line. Both panic if the text of
    // a number is not a number.
    String to_lines() const;

private:
    Value& set_value(Str key, Value value);
    Value& push_value(Value value);
};

void format_to(fmt::Formatter& out, const Value& value);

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

template <class T> Value Value::make(T&& value) {
    using Plain = core::Plain<T>;
    if constexpr (core::Same<Plain, Value>) {
        static_assert(!core::Reference<T>, "move the Value, or use clone()");
        return core::move(value);
    } else if constexpr (core::Same<Plain, core::None>) {
        return {};
    } else if constexpr (core::Bool<Plain>) {
        return {.kind = Kind::boolean, .boolean = value};
    } else if constexpr (core::Number<Plain>) {
        if constexpr (core::Float<Plain>)
            core::check(__builtin_isfinite(value), "JSON has no infinite numbers and no NaN");
        return {.kind = Kind::number, .string = fmt::format("{}", value)};
    } else if constexpr (core::ConvertibleTo<const Plain&, Str>) {
        return {.kind = Kind::string, .string = String(static_cast<Str>(value))};
    } else if constexpr (requires { core::Span(value); }) {
        Value result{.kind = Kind::array};
        for (const auto& item : core::Span(value))
            result.items.push(make(item));
        return result;
    } else {
        static_assert(requires { value.value_or(*value); }, "JSON cannot have such a value");
        return value ? make(*value) : Value();
    }
}

}  // namespace json
