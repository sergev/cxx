import core;
import collections;
import env;
import fetch;
import fs;
import io;
import time;

static int fail(core::Str message) {
    io::eprintln("fetch: {}", message);
    return 2;
}

int main() {
    collections::Vec<core::Str> arguments;
    for (core::Str argument : env::arguments())
        arguments.push(argument);
    auto options = fetch::parse_options(arguments);
    if (!options)
        return fail(options.error());
    if (options->show_help) {
        io::print("{}", fetch::help_text);
        return 0;
    }
    for (const auto& list : options->lists) {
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
        options->jobs.append(*core::move(jobs));
    }
    if (auto name = fetch::find_conflict(options->jobs)) {
        io::eprintln("fetch: two addresses would give the file '{}'; use -o", *name);
        return 2;
    }
    auto start = time::Instant::now();
    auto summary = fetch::download_all(*options);
    if (!options->quiet)
        io::eprintln("{} files, {}, in {:.1} s", summary.files, fetch::format_size(summary.bytes),
                     start.elapsed().to_seconds_f64());
    return summary.failures > 0 ? 1 : 0;
}
