#pragma once

#include <string>
#include <string_view>

// The SHA-256 hash of `data` as 64 hexadecimal digits.
std::string sha256(std::string_view data);
