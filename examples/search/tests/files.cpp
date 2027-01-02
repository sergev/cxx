import core;
import collections;
import fs;
import search;
import test;
import text;

using core::Str;

static text::String output(Str pattern, search::Options options, bool color = false) {
    auto compiled = *search::Pattern::compile(pattern, options.matching);
    return search::search_text("one\ntwo\r\nthree one\n", "f", compiled, options, color).output;
}

static test::Case text_output{"output", [] {
    test::equal(output("o", {}), "f:one\nf:two\nf:three one\n");
    test::equal(output("^t", {.show_numbers = true}), "f:2:two\nf:3:three one\n");
    test::equal(output("o", {.count_only = true}), "f:3\n");
    test::equal(output("o", {.names_only = true}), "f\n");
    test::equal(output("t", {.invert = true}), "f:one\n");
    test::equal(output("e+", {}, true),
                "\x1b[35mf\x1b[0m:on\x1b[1;31me\x1b[0m\n"
                "\x1b[35mf\x1b[0m:thr\x1b[1;31mee\x1b[0m on\x1b[1;31me\x1b[0m\n");
}};

static test::Case command_line{"command line", [] {
    auto parse = [](std::initializer_list<Str> list) {
        collections::Vec<Str> arguments;
        for (Str argument : list)
            arguments.push(argument);
        return search::parse_options(arguments);
    };
    auto options = *parse({"-rn", "--color=never", "-j4", "x", "--", "-a"});
    test::check(options.recursive && options.show_numbers && options.threads == 4);
    test::check(options.color == false);
    test::equal(options.pattern, "x");
    test::equal(options.paths[0], "-a");
    test::equal(parse({"-q"}).error(), "unknown option '-q'");
    test::equal(parse({"--color"}).error(), "option '--color' needs a value");
    test::equal(parse({"-j", "0", "x"}).error(), "'0' is not a number of threads");
    test::equal(parse({}).error(), "a pattern is missing; see --help");
}};
