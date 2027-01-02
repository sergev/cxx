// Getting the files.
export module fetch:download;

import core;
import process;
import text;
import :job;
import :options;

export namespace fetch {

struct Summary {
    usize files = 0, failures = 0;
    u64 bytes = 0;
    Option<process::Signal> stopped_by{};
};

// Downloads everything in `options.jobs`. Writes messages to standard error.
//
// The first signal ends this early, and leaves no half files. Then the next one ends the program.
Summary download_all(const Options& options, Option<process::Signals> signals = core::none);

}  // namespace fetch
