import core;
import cli;
import collections;
import fmt;
import search;
import test;
import text;

using core::Str;
using text::String;

// Reads a command line. Returns what is wrong with it, or "".
static String parse(search::Options& options, std::initializer_list<Str> arguments) {
    cli::Parser parser("search");
    search::declare_options(parser, options);
    auto outcome = parser.parse({arguments.begin(), arguments.size()});
    return outcome ? String() : String(outcome.error().message());
}

static test::Case command_line{"command line", [] {
    search::Options options;
    test::equal(parse(options, {"-rn", "--color=never", "-j4", "x", "--", "-a"}), "");
    test::check(options.recursive && options.show_numbers && options.threads == 4);
    test::check(options.color == false);
    test::equal(options.pattern, "x");
    test::equal(options.paths[0], "-a");
    test::equal(parse(options, {"-q"}), "unknown option '-q'");
    test::equal(parse(options, {"-j", "0", "x"}), "wrong value '0' for '-j': not a number from 1 to 1000");
    test::equal(parse(options, {}), "the argument <pattern> is missing");
}};

// What the pattern finds, as "start-end", or "no", or what is wrong with it.
static String found(Str text, search::Options options) {
    auto pattern = search::compile_pattern(options);
    if (!pattern)
        return fmt::format("{}: {}", pattern.error().position, pattern.error());
    auto match = pattern->find(text);
    return match ? fmt::format("{}-{}", match->position, match->end()) : String("no");
}

static test::Case patterns{"patterns", [] {
    test::equal(found("xAbD", {.pattern = String("aB[c-d]"), .ignore_case = true}), "1-4");
    test::equal(found("abc a.c", {.pattern = String("a.c"), .is_literal = true}), "4-7");
    test::equal(found("this is", {.pattern = String("is"), .whole_words = true}), "5-7");
    test::equal(found("xa b", {.pattern = String("a|b"), .whole_words = true}), "3-4");
    // The position is the one in the pattern of the user.
    test::equal(found("", {.pattern = String("a(b"), .whole_words = true}), "1: a ')' is missing");
    test::equal(found("", {.pattern = String("a)(b"), .whole_words = true}),
                "1: there is no '(' for this ')'");
}};
