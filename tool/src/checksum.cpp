module cxx;

import core;
import crypto;

namespace cxx {

String hex_of(const crypto::Digest& digest) {
    constexpr Str digits = "0123456789abcdef";
    String result;
    for (u8 byte : digest.bytes()) {
        result.push(digits[byte >> 4]);
        result.push(digits[byte & 15]);
    }
    return result;
}

}  // namespace cxx
