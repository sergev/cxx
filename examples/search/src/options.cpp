module search;

import core;
import collections;
import fmt;
import text;

namespace search {

const Str help_text =
    "Usage: search [options] <pattern> [file or directory]...\n"
    "\n"
    "  -i, --ignore-case   Small and large letters are the same\n"
    "  -F, --literal       The pattern is ordinary text\n"
    "  -w, --word          Only whole words\n"
    "  -v, --invert        Lines that do not match\n"
    "  -n, --number        Show the numbers of the lines\n"
    "  -c, --count         Show only how many lines there are\n"
    "  -l, --files         Show only the names of the files\n"
    "  -r, --recursive     Search directories\n"
    "  -j, --threads <n>   How many files to search at once\n"
    "      --color <when>  always, never or auto\n"
    "  -h, --help          Show this text\n"
    "\n"
    "Without a file, reads standard input. The status is 0 if something was found, 1 if not, and 2\n"
    "after an error.\n";

core::Result<Options, String> parse_options(const Vec<Str>& arguments) {
    Options options;
    bool has_pattern = false, only_names_follow = false;

    struct Flag {
        char letter;
        Str name;
        bool& target;
    } flags[] = {
        {'i', "ignore-case", options.matching.ignore_case},
        {'F', "literal", options.matching.is_literal},
        {'w', "word", options.matching.whole_words},
        {'v', "invert", options.invert},
        {'n', "number", options.show_numbers},
        {'c', "count", options.count_only},
        {'l', "files", options.names_only},
        {'r', "recursive", options.recursive},
        {'h', "help", options.show_help},
    };

    usize index = 0;
    auto value_of = [&](Str name, Option<Str> attached) -> core::Result<Str, String> {
        if (attached)
            return *attached;
        if (++index >= arguments.size())
            return fmt::format("option '{}' needs a value", name);
        return arguments[index];
    };
    auto set_threads = [&](Str value) -> Option<String> {
        auto number = text::parse<usize>(value);
        if (!number || *number == 0 || *number > 1000)
            return fmt::format("'{}' is not a number of threads", value);
        options.threads = *number;
        return core::none;
    };

    for (; index < arguments.size(); index++) {
        Str argument = arguments[index];
        if (only_names_follow || argument == "-" || !text::starts_with(argument, "-")) {
            if (has_pattern)
                options.paths.emplace(argument);
            else
                options.pattern = String(argument);
            has_pattern = true;
            continue;
        }
        if (argument == "--") {
            only_names_follow = true;
            continue;
        }
        if (auto name = text::strip_prefix(argument, "--")) {
            Option<Str> attached;
            if (auto halves = text::split_once(*name, "=")) {
                name = halves->before;
                attached = halves->after;
            }
            if (*name == "threads" || *name == "color") {
                auto value = value_of(argument, attached);
                if (!value)
                    return core::move(value.error());
                if (*name == "threads") {
                    if (auto problem = set_threads(*value))
                        return *core::move(problem);
                } else if (*value == "always" || *value == "never") {
                    options.color = *value == "always";
                } else if (*value != "auto") {
                    return fmt::format("--color must be always, never or auto, not '{}'", *value);
                }
                continue;
            }
            bool found = false;
            for (Flag& flag : flags)
                if (flag.name == *name && !attached)
                    found = flag.target = true;
            if (!found)
                return fmt::format("unknown option '{}'", argument);
            continue;
        }
        // Several letters can stand together, as in -rn.
        for (usize i = 1; i < argument.size(); i++) {
            if (argument[i] == 'j') {
                Str attached = argument.slice_from(i + 1);
                auto value = value_of("-j", attached.is_empty() ? Option<Str>() : attached);
                if (!value)
                    return core::move(value.error());
                if (auto problem = set_threads(*value))
                    return *core::move(problem);
                break;
            }
            bool found = false;
            for (Flag& flag : flags)
                if (flag.letter == argument[i])
                    found = flag.target = true;
            if (!found)
                return fmt::format("unknown option '-{}'", argument.slice_from(i));
        }
    }
    if (!has_pattern && !options.show_help)
        return String("a pattern is missing; see --help");
    return options;
}

}  // namespace search
