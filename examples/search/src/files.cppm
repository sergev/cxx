// Searching in files.
export module search:files;

import core;
import io;
import regex;
import text;
import :options;

export namespace search {

using regex::Regex;

struct Outcome {
    usize lines = 0;    // that were found
    usize errors = 0;   // files that could not be read
};

// What is shown for one text. `name` is empty if it is not shown.
struct Found {
    usize lines = 0;
    String output{};
};
Found search_text(Str content, Str name, const Regex& pattern, const Options& options, bool color);

// Searches everything that the options name, and writes the results in that order.
Outcome search_all(const Regex& pattern, const Options& options);

}  // namespace search
