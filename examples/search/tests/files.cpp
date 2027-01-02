import core;
import search;
import test;
import text;

using core::Str;

static text::String output(Str pattern, search::Options options, bool color = false) {
    options.pattern = text::String(pattern);
    auto compiled = *search::compile_pattern(options);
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
    // Nothing to color where the match is empty
    test::equal(output("n*$", {.names_only = false}, true),
                "\x1b[35mf\x1b[0m:one\n\x1b[35mf\x1b[0m:two\n\x1b[35mf\x1b[0m:three one\n");
}};
