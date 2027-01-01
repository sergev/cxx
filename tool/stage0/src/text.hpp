// Helpers shared by the TOML and JSON code.
#pragma once

#include <string>
#include <string_view>

// Appends a Unicode character in UTF-8.
void append_utf8(std::string& out, unsigned long code);

// Parses `count` hexadecimal digits at the start of `text`. Returns -1 if there are fewer.
long parse_hex(std::string_view text, int count);

// A string in double quotes with the escapes that TOML and JSON have in common.
std::string quote(std::string_view text);
