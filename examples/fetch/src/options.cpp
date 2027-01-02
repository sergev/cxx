module fetch;

import core;
import cli;
import collections;
import text;

namespace fetch {

using Taken = core::Result<void, String>;

// "500K" or "20M"
static Taken take_size(Str text, u64& result) {
    u64 unit = 1;
    Str digits = text;
    struct {
        Str name;
        u64 size;
    } units[] = {{"K", 1000}, {"M", 1000'000}, {"G", 1000'000'000}};
    for (auto& [name, size] : units)
        if (auto rest = text::strip_suffix(text, name)) {
            digits = *rest;
            unit = size;
        }
    auto number = text::parse<u64>(digits);
    if (!number || __builtin_mul_overflow(*number, unit, &result))
        return String("not a size");
    return {};
}

void declare_options(cli::Parser& parser, Options& options) {
    parser.option("-o, --output <file>", options.next.file, "The name for the next address");
    parser.option("-s, --sha256 <digits>", [&options](Str value) -> Taken {
        if (!is_checksum(value))
            return String("not a SHA-256");
        options.next.checksum = String(value);
        return {};
    }, "The checksum of the next address");
    parser.option("-i, --input <file>", options.lists,
                  "Read addresses from a file: address [checksum] [name]");
    parser.option("-d, --directory <dir>", options.directory, "Where the files go");
    parser.option("-j, --threads <n>", cli::between(options.threads, 1, 100),
                  "How many files at once");
    parser.option("-t, --attempts <n>", cli::between(options.attempts, 1, 100), "How often to try");
    parser.option("-m, --max-size <n>",
                  [&options](Str value) { return take_size(value, options.limit); },
                  "The largest file, such as 500K, 20M or 1G");
    parser.flag("-f, --force", options.replace, "Replace files that exist");
    parser.flag("-q, --quiet", options.quiet, "Show only errors");
    // Each address takes what was said before it.
    parser.argument("[<address>...]", [&options](Str address) -> Taken {
        Job job = core::exchange(options.next, Job());
        job.address = String(address);
        if (job.file.is_empty())
            job.file = file_name_of(address);
        options.jobs.push(core::move(job));
        return {};
    });
}

Option<Str> check_options(const Options& options) {
    if (!options.next.file.is_empty() || !options.next.checksum.is_empty())
        return Str("-o and -s must come before an address");
    if (options.jobs.is_empty() && options.lists.is_empty())
        return Str("an address is missing; see --help");
    return core::none;
}

}  // namespace fetch
