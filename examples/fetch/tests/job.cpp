import core;
import cli;
import collections;
import fetch;
import test;
import text;

using core::Str;

static constexpr Str sum = "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA";

static test::Case names{"file names", [] {
    test::equal(fetch::file_name_of("https://a/b/c.zip"), "c.zip");
    test::equal(fetch::file_name_of("https://a/b/c.zip?x=/y"), "c.zip");
    test::equal(fetch::file_name_of("https://a/b%20c%C3%A4.txt"), "b cä.txt");
    test::equal(fetch::file_name_of("https://a/100%"), "100%");
    test::equal(fetch::file_name_of("https://a/%ff"), "%ff");
    for (Str address : {Str("https://a"), Str("https://a/b/"), Str("https://a/.profile"),
                        Str("https://a/%2e%2e%2fx"), Str("https://a/x%0ay")})
        test::equal(fetch::file_name_of(address), "index.html");
}};

static test::Case lists{"lists", [] {
    text::String content("# files\n\nhttps://a/b  new.txt ");
    content.append(sum);
    content.append(" # note\r\nhttps://a/c\n");
    auto jobs = *fetch::parse_list(content);
    test::equal(jobs.size(), 2u);
    test::equal(jobs[0].file, "new.txt");
    test::equal(jobs[0].checksum[0], 'a');
    test::equal(jobs[1].file, "c");
    test::equal(fetch::parse_list("\nname\n").error(), "line 2: the address is missing");
    test::equal(fetch::parse_list("http://a x y").error(), "line 1: 'y' is one too many");
    test::equal(*fetch::find_conflict(*fetch::parse_list("http://a/x\nhttp://b/x")), "x");
}};

static test::Case sizes{"sizes", [] {
    test::equal(fetch::format_size(999), "999 bytes");
    test::equal(fetch::format_size(1500), "1.5 KB");
    test::equal(fetch::format_size(999'960), "1.0 MB");
    test::equal(fetch::format_size(5'000'000'000'000), "5.0 TB");
}};

static test::Case widths{"shorten", [] {
    test::equal(fetch::shorten("größe", 5), "größe");
    test::equal(fetch::shorten("größe", 4), "…öße");
    test::equal(fetch::shorten("größe", 1), "…");
    test::equal(fetch::shorten("", 1), "");
}};

// Reads a command line. Returns what is wrong with it, or "".
static text::String parse(fetch::Options& options, std::initializer_list<Str> arguments) {
    cli::Parser parser("fetch");
    fetch::declare_options(parser, options);
    auto outcome = parser.parse({arguments.begin(), arguments.size()});
    return text::String(outcome ? fetch::check_options(options).value_or("") : outcome.error().message());
}

static test::Case options{"command line", [] {
    fetch::Options options;
    test::equal(parse(options, {"-o", "x", "http://a/b", "http://a/c", "-m", "20M", "-j", "9"}), "");
    test::equal(options.jobs[0].file, "x");
    test::equal(options.jobs[1].file, "c");
    test::check(options.limit == 20'000'000 && options.threads == 9);
    test::equal(parse(options, {"http://a", "-o", "x"}), "-o and -s must come before an address");
    test::equal(parse(options, {"-m", "99999999999999999999G", "x"}),
                "wrong value '99999999999999999999G' for '-m': not a size");
    test::equal(parse(options, {"-s", "12", "x"}), "wrong value '12' for '-s': not a SHA-256");
    fetch::Options nothing;
    test::equal(parse(nothing, {"-q"}), "an address is missing; see --help");
}};
