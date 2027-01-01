// JSON parser for the output of clang-scan-deps.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "result.hpp"

namespace json {

enum class Kind { null, boolean, number, string, array, object };

struct Member;

struct Value {
    Kind kind = Kind::null;
    bool boolean = false;
    std::string string{};  // string, or the text of a number
    std::vector<Value> items{};
    std::vector<Member> members{};

    const Value* find(std::string_view key) const;
};

struct Member {
    std::string key;
    Value value;
};

Result<Value> parse(std::string_view text);

}  // namespace json
