// The command line.
export module fetch:options;

import core;
import cli;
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
    Job next{};  // what is known about the next address, while the command line is read
};

// Tells the parser where to put what the user writes. The options must stay where they are.
void declare_options(cli::Parser& parser, Options& options);

// What the parser cannot know: whether the options fit together. Returns what is wrong.
Option<Str> check_options(const Options& options);

}  // namespace fetch
