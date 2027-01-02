// Nothing here is exported. Small rules that clients and servers share.
export module http:syntax;

import core;

using core::Option, core::Str, core::u64;

// Whether it is a word in the sense of HTTP, such as the name of a header.
bool is_token(Str text);
// Small and large letters are the same.
bool is_same(Str a, Str b);
// A number of digits and nothing else.
Option<u64> parse_number(Str text, core::u32 base);
