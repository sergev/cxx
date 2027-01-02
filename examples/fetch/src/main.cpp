import core;
import cli;
import fetch;
import fs;
import io;
import process;
import time;

static int fail(core::Str message) {
    io::eprintln("fetch: {}", message);
    return 2;
}

int main() {
    fetch::Options options;
    cli::Parser parser("fetch", "Downloads files.");
    fetch::declare_options(parser, options);
    if (auto status = parser.run())
        return *status;
    if (auto problem = fetch::check_options(options))
        return fail(*problem);
    for (const auto& list : options.lists) {
        auto content = list == "-" ? io::stdin().read_text() : fs::read_text(list);
        if (!content) {
            io::eprintln("fetch: cannot read '{}': {}", list, content.error());
            return 2;
        }
        auto jobs = fetch::parse_list(*content);
        if (!jobs) {
            io::eprintln("fetch: {}: {}", list, jobs.error());
            return 2;
        }
        options.jobs.append(*core::move(jobs));
    }
    if (auto name = fetch::find_conflict(options.jobs)) {
        io::eprintln("fetch: two addresses would give the file '{}'; use -o", *name);
        return 2;
    }
    auto start = time::Instant::now();
    using process::Signal;
    auto signals =
        process::Signals::create({Signal::interrupt, Signal::terminate, Signal::hang_up});
    if (!signals) {
        io::eprintln("fetch: cannot wait for signals: {}", signals.error());
        return 2;
    }
    auto summary = fetch::download_all(options, *core::move(signals));
    if (!options.quiet)
        io::eprintln("{} files, {}, in {:.1} s", summary.files, fetch::format_size(summary.bytes),
                     start.elapsed().to_seconds_f64());
    if (summary.stopped_by) {
        io::eprintln("stopped; {} files are missing", options.jobs.size() - summary.files);
        return process::shell_code(*summary.stopped_by);
    }
    return summary.failures > 0 ? 1 : 0;
}
