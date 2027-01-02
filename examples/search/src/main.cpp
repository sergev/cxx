import core;
import collections;
import env;
import io;
import search;
import text;

int main() {
    collections::Vec<core::Str> arguments;
    for (core::Str argument : env::arguments())
        arguments.push(argument);
    auto options = search::parse_options(arguments);
    if (!options) {
        io::eprintln("search: {}", options.error());
        return 2;
    }
    if (options->show_help) {
        io::print("{}", search::help_text);
        return 0;
    }
    auto pattern = search::Pattern::compile(options->pattern, options->matching);
    if (!pattern) {
        io::eprintln("search: the pattern is wrong: {}", pattern.error());
        text::String space;
        for (core::usize i = 0; i < pattern.error().position; i++)
            space.push(' ');
        io::eprintln("  {}\n  {}^", options->pattern, space);
        return 2;
    }
    auto outcome = search::search_all(*pattern, *options);
    if (outcome.errors > 0)
        return 2;
    return outcome.lines > 0 ? 0 : 1;
}
