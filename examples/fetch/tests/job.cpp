import core;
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
    for (Str address : {Str("https://a"), Str("https://a/b/"), Str("https://a/.profile"),
                        Str("https://a/%2e%2e%2fx"), Str("https://a/x%0ay"), Str("https://a/%ff")})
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

static test::Case options{"command line", [] {
    auto parse = [](std::initializer_list<Str> list) {
        collections::Vec<Str> arguments;
        for (Str argument : list)
            arguments.push(argument);
        return fetch::parse_options(arguments);
    };
    auto options = *parse({"-o", "x", "http://a/b", "http://a/c", "-m", "20M", "-j", "9"});
    test::equal(options.jobs[0].file, "x");
    test::equal(options.jobs[1].file, "c");
    test::check(options.limit == 20'000'000 && options.threads == 9);
    test::equal(parse({"-o"}).error(), "option '-o' needs a value");
    test::equal(parse({"http://a", "-o", "x"}).error(), "-o and -s must come before an address");
    test::equal(parse({"-m", "99999999999999999999G", "x"}).error(), "'99999999999999999999G' is not a size");
}};
