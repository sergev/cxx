// JSON parser for the output of clang-scan-deps.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "result.hpp"

namespace json {

enum class Kind { null, boolean, number, string, array, object };

struct Value {
    Kind kind = Kind::null;
    bool boolean = false;
    std::string string{};  // string, or the text of a number
    std::vector<Value> items{};    // array
    std::vector<Value> members{};  // object
    std::string key{};             // if it is a member of an object

    const Value* find(std::string_view key) const;
};

Result<Value> parse(std::string_view text);

}  // namespace json
