import core;
import cli;
import io;
import search;
import text;

int main() {
    search::Options options;
    cli::Parser parser("search", "Finds lines in files.");
    search::declare_options(parser, options);
    if (auto status = parser.run())
        return *status;
    auto pattern = search::compile_pattern(options);
    if (!pattern) {
        io::eprintln("search: the pattern is wrong: {}", pattern.error());
        io::eprintln("  {}\n  {}^", options.pattern, text::repeat(" ", pattern.error().position));
        return 2;
    }
    auto outcome = search::search_all(*pattern, options);
    if (outcome.errors > 0)
        return 2;
    return outcome.lines > 0 ? 0 : 1;
}
