// The command line.
export module fetch:options;

import core;
import collections;
import text;
import :job;

export namespace fetch {

struct Options {
    Vec<Job> jobs{};
    Vec<String> lists{};  // files with more jobs
    String directory{"."};
    usize threads = 4;
    usize attempts = 3;
    u64 limit = core::max_of<u64>;
    bool replace = false;
    bool quiet = false;
    bool show_help = false;
};

core::Result<Options, String> parse_options(const Vec<Str>& arguments);
extern const Str help_text;

}  // namespace fetch
