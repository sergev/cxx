// The command line.
export module search:options;

import core;
import collections;
import text;
import :pattern;

export namespace search {

struct Options {
    String pattern{};
    Vec<String> paths{};
    Pattern::Options matching{};
    bool invert = false;
    bool show_numbers = false;
    bool count_only = false;
    bool names_only = false;
    bool recursive = false;
    bool show_help = false;
    Option<bool> color{};  // nothing: only on a terminal
    usize threads = 0;     // 0: as many as there are processors
};

core::Result<Options, String> parse_options(const Vec<Str>& arguments);
extern const Str help_text;

}  // namespace search
