// Parser for the part of TOML that manifests use: tables, arrays of tables, inline tables,
// arrays, strings on one line, integers and booleans. Anything else is an error.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "result.hpp"

namespace toml {

enum class Kind { string, integer, boolean, array, table };

struct Member;

struct Value {
    Kind kind = Kind::table;
    int line = 0;
    std::string string{};
    long long integer = 0;
    bool boolean = false;
    std::vector<Value> items{};     // array
    std::vector<Member> members{};  // table, in the order of the file

    // How the value was written, which decides whether a later header may add to it.
    enum class Origin {
        value,     // after '=', so it is complete
        header,    // [a]: may get subtables, but not a second [a]
        implicit,  // the `a` of [a.b]: may still get its own [a]
        list,      // the array made by [[a]]
    } origin = Origin::value;

    const Value* find(std::string_view key) const;
};

struct Member {
    std::string key;
    int line;
    Value value;
};

// "a string", "an integer", ...
const char* name(Kind kind);

// Returns the top-level table. Errors give `file` and the line.
Result<Value> parse(std::string_view text, const std::string& file);

// Writes a string with quotes and escapes.
std::string quote(std::string_view text);

}  // namespace toml
