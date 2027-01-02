// The command line.
export module search:options;

import core;
import cli;
import collections;
import regex;
import text;

using collections::Vec;
using core::Option;
using core::Str;
using core::u8;
using core::usize;
using text::String;

export namespace search {

struct Options {
    String pattern{};
    Vec<String> paths{};
    bool ignore_case = false;
    bool is_literal = false;
    bool whole_words = false;
    bool invert = false;
    bool show_numbers = false;
    bool count_only = false;
    bool names_only = false;
    bool recursive = false;
    Option<bool> color{};  // nothing: only on a terminal
    usize threads = 0;     // 0: as many as there are processors
};

// Tells the parser where to put what the user writes. The options must stay where they are.
void declare_options(cli::Parser& parser, Options& options);

// The pattern of the options, ready for searching.
regex::Result<regex::Regex> compile_pattern(const Options& options);

}  // namespace search
