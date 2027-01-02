module fetch;

import core;
import collections;
import fmt;
import text;

namespace fetch {

const Str help_text =
    "Usage: fetch [options] <address>...\n"
    "\n"
    "  -o, --output <file>     The name for the next address\n"
    "  -s, --sha256 <digits>   The checksum of the next address\n"
    "  -i, --input <file>      Read addresses from a file: address [checksum] [name]\n"
    "  -d, --directory <dir>   Where the files go\n"
    "  -j, --threads <n>       How many files at once; normally 4\n"
    "  -t, --attempts <n>      How often to try; normally 3\n"
    "  -m, --max-size <n>      The largest file, such as 500K, 20M or 1G\n"
    "  -f, --force             Replace files that exist\n"
    "  -q, --quiet             Show only errors\n"
    "  -h, --help              Show this text\n";

static core::Result<u64, String> parse_size(Str text) {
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
    u64 result;
    if (!number || __builtin_mul_overflow(*number, unit, &result))
        return fmt::format("'{}' is not a size", text);
    return result;
}

core::Result<Options, String> parse_options(const Vec<Str>& arguments) {
    Options options;
    Job next;
    for (usize i = 0; i < arguments.size(); i++) {
        Str argument = arguments[i];
        auto is = [&](Str letter, Str name) { return argument == letter || argument == name; };
        if (is("-f", "--force")) {
            options.replace = true;
        } else if (is("-q", "--quiet")) {
            options.quiet = true;
        } else if (is("-h", "--help")) {
            options.show_help = true;
            return options;
        } else if (!text::starts_with(argument, "-")) {
            next.address = String(argument);
            if (next.file.is_empty())
                next.file = file_name_of(argument);
            options.jobs.push(core::exchange(next, Job()));
        } else {
            bool is_known = is("-o", "--output") || is("-s", "--sha256") || is("-i", "--input") ||
                            is("-d", "--directory") || is("-j", "--threads") ||
                            is("-t", "--attempts") || is("-m", "--max-size");
            if (!is_known)
                return fmt::format("unknown option '{}'", argument);
            if (i + 1 == arguments.size())
                return fmt::format("option '{}' needs a value", argument);
            Str value = arguments[++i];
            if (is("-o", "--output")) {
                next.file = String(value);
            } else if (is("-i", "--input")) {
                options.lists.emplace(value);
            } else if (is("-d", "--directory")) {
                options.directory = String(value);
            } else if (is("-s", "--sha256")) {
                if (!is_checksum(value))
                    return fmt::format("'{}' is not a SHA-256", value);
                next.checksum = String(value);
            } else if (is("-m", "--max-size")) {
                auto size = parse_size(value);
                if (!size)
                    return core::move(size.error());
                options.limit = *size;
            } else {
                auto number = text::parse<usize>(value);
                if (!number || *number == 0 || *number > 100)
                    return fmt::format("'{}' must be a number from 1 to 100, not '{}'", argument, value);
                (is("-j", "--threads") ? options.threads : options.attempts) = *number;
            }
        }
    }
    if (!next.file.is_empty() || !next.checksum.is_empty())
        return String("-o and -s must come before an address");
    if (options.jobs.is_empty() && options.lists.is_empty())
        return String("an address is missing; see --help");
    return options;
}

}  // namespace fetch
