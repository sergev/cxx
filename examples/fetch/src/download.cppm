// Getting the files.
export module fetch:download;

import core;
import text;
import :job;
import :options;

export namespace fetch {

struct Summary {
    usize files = 0, failures = 0;
    u64 bytes = 0;
};

// Downloads everything in `options.jobs`. Writes messages to standard error.
Summary download_all(const Options& options);

}  // namespace fetch
