module search;

import core;
import cli;
import regex;
import text;

namespace search {

void declare_options(cli::Parser& parser, Options& options) {
    parser.flag("-i, --ignore-case", options.ignore_case, "Small and large letters are the same");
    parser.flag("-F, --literal", options.is_literal, "The pattern is ordinary text");
    parser.flag("-w, --word", options.whole_words, "Only whole words");
    parser.flag("-v, --invert", options.invert, "Lines that do not match");
    parser.flag("-n, --number", options.show_numbers, "Show the numbers of the lines");
    parser.flag("-c, --count", options.count_only, "Show only how many lines there are");
    parser.flag("-l, --files", options.names_only, "Show only the names of the files");
    parser.flag("-r, --recursive", options.recursive, "Search directories");
    parser.option("-j, --threads <n>", cli::between(options.threads, 1, 1000),
                  "How many files to search at once; normally one for each processor");
    parser.option("--color <when>",
                  cli::choice(options.color,
                              {{"always", true}, {"never", false}, {"auto", core::none}}),
                  "When to use colors");
    parser.argument("<pattern>", options.pattern);
    parser.argument("[<path>...]", options.paths, "Files, or directories with -r");
    parser.notes("Without a path, reads standard input, or searches the current directory with -r.\n"
                 "The status is 0 if something was found, 1 if not, and 2 after an error.");
}

regex::Result<regex::Regex> compile_pattern(const Options& options) {
    const regex::Options how{.ignore_case = options.ignore_case};
    const String pattern = options.is_literal ? regex::escape(options.pattern)
                                              : options.pattern.clone();
    // Alone first, so that an error has the right position.
    auto result = regex::Regex::compile(pattern, how);
    if (!result || !options.whole_words)
        return result;
    return regex::Regex::compile(text::concat("\\b(?:", pattern, ")\\b"), how);
}

}  // namespace search
