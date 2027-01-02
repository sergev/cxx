import core;
import cli;
import collections;
import fmt;
import test;
import text;
import time;

using namespace core;
using cli::ErrorKind, cli::Outcome, cli::Parser;
using collections::Vec;
using text::String;

static cli::Result<Outcome> parse(Parser& parser, std::initializer_list<Str> arguments) {
    return parser.parse({arguments.begin(), arguments.size()});
}

static void succeed(Parser& parser, std::initializer_list<Str> arguments,
                    Location at = Location::here()) {
    auto result = parse(parser, arguments);
    if (!result)
        test::fail(result.error().message(), at);
    test::check(*result == Outcome::ready, at);
}

static void fail(Parser& parser, std::initializer_list<Str> arguments, ErrorKind kind, Str message,
                 Location at = Location::here()) {
    auto result = parse(parser, arguments);
    test::check(!result, at);
    test::equal(result.error().message(), message, at);
    test::check(result.error().kind == kind, at);
}

static test::Case values{"values of all kinds", [] {
    i8 small = 1;
    u64 large = 0;
    f64 real = 0;
    String text;
    Str view;
    auto date = *time::Date::make(2000, 1, 1);
    Option<i32> maybe;
    Option<String> name;
    Vec<u32> list;
    Vec<time::Date> dates;
    Parser parser("x");
    parser.option("-s, --small <n>", small, "");
    parser.option("--large <n>", large, "");
    parser.option("-r <n>", real, "");
    parser.option("-t, --text <text>", text, "");
    parser.option("--view <text>", view, "");
    parser.option("--date <day>", date, "");
    parser.option("-m, --maybe <n>", maybe, "");
    parser.option("--name <name>", name, "");
    parser.option("-l, --list <n>", list, "");
    parser.option("--dates <day>", dates, "");

    succeed(parser, {});
    test::check(small == 1 && !maybe && !name && list.is_empty());
    succeed(parser, {"-s", "-128", "--large=18446744073709551615", "-r1.5", "-t", "", "--view", "--view",
                     "--date", "2026-12-31", "-m5", "--name=", "-l", "1", "-l2", "--list=3",
                     "--dates", "2001-01-01", "--dates", "2002-02-02"});
    test::equal(small, -128);
    test::equal(large, max_of<u64>);
    test::equal(real, 1.5);
    test::equal(text, "");
    test::equal(view, "--view");
    test::equal(date, *time::Date::make(2026, 12, 31));
    test::check(maybe == 5 && *name == "");
    test::equal(fmt::format("{} {}", list, dates), "[1, 2, 3] [2001-01-01, 2002-02-02]");
    succeed(parser, {"-s1", "-s2", "--text=a=b", "-tc d"});
    test::equal(small, 2);
    test::equal(text, "c d");

    using enum ErrorKind;
    fail(parser, {"-s", "128"}, invalid_value, "wrong value '128' for '-s': not a number from -128 to 127");
    fail(parser, {"--small=x"}, invalid_value, "wrong value 'x' for '--small': not a number");
    fail(parser, {"--small="}, invalid_value, "wrong value '' for '--small': not a number");
    fail(parser, {"--large", "-1"}, invalid_value,
         "wrong value '-1' for '--large': not a number from 0 to 18446744073709551615");
    fail(parser, {"--date", "2026-02-30"}, invalid_value, "wrong value '2026-02-30' for '--date': the value is out of range");
    fail(parser, {"-t"}, missing_value, "the option '-t' needs a value <text>");
    fail(parser, {"--text"}, missing_value, "the option '--text' needs a value <text>");
}};

static test::Case flags{"flags", [] {
    bool quiet = false, recursive = false;
    u8 level = 0;
    int calls = 0;
    Parser parser("x");
    parser.flag("-q, --quiet", quiet, "");
    parser.flag("-r", recursive, "");
    parser.flag("-v, --verbose", level, "");
    parser.flag("--call", [&] { calls++; }, "");
    succeed(parser, {"-qv", "--verbose", "--call", "-v", "--call"});
    test::check(quiet && !recursive && level == 3 && calls == 2);
    succeed(parser, {"-rq"});
    test::check(recursive);
    level = 255;
    succeed(parser, {"-v"});
    test::equal(level, 255);
    fail(parser, {"--quiet=yes"}, ErrorKind::unexpected_value, "the option '--quiet' takes no value");
    fail(parser, {"--quiet="}, ErrorKind::unexpected_value, "the option '--quiet' takes no value");
    fail(parser, {"-qx"}, ErrorKind::unknown_option, "unknown option '-x'");
    fail(parser, {"-q\u00e9"}, ErrorKind::unknown_option, "unknown option '-q\u00e9'");
    fail(parser, {"-q-"}, ErrorKind::unknown_option, "unknown option '-q-'");
}};

static test::Case limits{"between and choice", [] {
    u32 threads = 4;
    f32 share = 0.5f;
    Option<bool> color;
    Parser parser("x");
    parser.option("-j <n>", cli::between(threads, 1, 100), "");
    parser.option("--share <n>", cli::between(share, 0, 1), "");
    parser.option("--color <when>",
                  cli::choice(color, {{"always", true}, {"never", false}, {"auto", none}}), "");
    succeed(parser, {"-j1", "-j100", "--share=1", "--color", "never"});
    test::check(threads == 100 && share == 1 && color == false);
    succeed(parser, {"--color=auto"});
    test::check(!color);
    for (Str wrong : std::initializer_list<Str>{"0", "101", "x", "", "-1", "99999999999999999999"})
        fail(parser, {"-j", wrong}, ErrorKind::invalid_value,
             fmt::format("wrong value '{}' for '-j': not a number from 1 to 100", wrong));
    test::equal(threads, 100u);
    test::check(text::contains(parser.help(), "(normally 4)"));
    u32 automatic = 0;  // outside of the limits
    Parser other("x");
    other.option("-j <n>", cli::between(automatic, 1, 100), "");
    test::check(!text::contains(other.help(), "normally"));
    fail(parser, {"--share", "nan"}, ErrorKind::invalid_value,
         "wrong value 'nan' for '--share': not a number from 0.0 to 1.0");
    fail(parser, {"--color", "Always"}, ErrorKind::invalid_value,
         "wrong value 'Always' for '--color': not always, never or auto");
}};

static test::Case arguments{"arguments", [] {
    String from;
    Option<i32> count;
    Vec<String> rest;
    Parser parser("x");
    bool flag = false;
    parser.flag("-f", flag, "");
    parser.argument("<from>", from);
    parser.argument("[<count>]", count);
    parser.argument("[<more>...]", rest);
    fail(parser, {}, ErrorKind::missing_argument, "the argument <from> is missing");
    succeed(parser, {"a"});
    test::check(from == "a" && !count && rest.is_empty());
    succeed(parser, {"-", "-5", "-f", "b", "--", "-f", "--", "-.5"});
    test::equal(fmt::format("{} {} {} {}", from, count, flag, rest), "- -5 true [b, -f, --, -.5]");
    fail(parser, {"a", "b"}, ErrorKind::invalid_value, "wrong value 'b' for '<count>': not a number");
    fail(parser, {"a", "-x"}, ErrorKind::unknown_option, "unknown option '-x'");

    Parser none("x");
    fail(none, {"a"}, ErrorKind::unexpected_argument, "unexpected argument 'a'");
    Parser many("x");
    many.argument("<file>...", rest);
    fail(many, {}, ErrorKind::missing_argument, "the argument <file> is missing");

    // With an option that is a digit, a number is no argument.
    Parser digits("x");
    bool one = false;
    digits.flag("-1", one, "");
    digits.argument("[<n>]", count);
    succeed(digits, {"-1"});
    test::check(one);
    fail(digits, {"-5"}, ErrorKind::unknown_option, "unknown option '-5'");
}};

static test::Case order{"functions see the order", [] {
    String name, seen;
    Parser parser("x");
    parser.option("-o <name>", name, "");
    parser.option("-c <sum>", [&](Str sum) -> Result<void, String> {
        if (sum.size() != 2)
            return String("not a checksum");
        fmt::append(seen, "sum {};", sum);
        return {};
    }, "");
    auto add = [&](Str file) -> Result<void, String> {
        fmt::append(seen, "{} as '{}';", file, name);
        name.clear();
        return {};
    };
    parser.argument("<file>...", add);
    succeed(parser, {"-o", "x", "a", "b", "-c12", "-oy", "c"});
    test::equal(seen, "a as 'x';b as '';sum 12;c as 'y';");
    fail(parser, {"-c", "123", "a"}, ErrorKind::invalid_value, "wrong value '123' for '-c': not a checksum");
}};

static test::Case commands{"commands", [] {
    bool quiet = false, release = false, all = false;
    String name;
    Parser parser("tool", "Does things.");
    parser.version("1.2");
    parser.flag("-q, --quiet", quiet, "Show less");
    auto& build = parser.command("build", "Compile");
    build.flag("-r, --release", release, "Optimize");
    auto& remote = parser.command("remote", "Other places");
    auto& add = remote.command("add", "One more");
    add.flag("-r, --all", all, "");  // other commands can use the same names
    add.argument("<name>", name);

    succeed(parser, {"build", "-rq"});
    test::check(build.is_chosen() && !remote.is_chosen() && release && quiet);
    succeed(parser, {"-q", "remote", "-q", "add", "-r", "here"});
    test::check(!build.is_chosen() && remote.is_chosen() && add.is_chosen() && all && name == "here");

    fail(parser, {"-q"}, ErrorKind::missing_command, "a command is missing");
    fail(parser, {"remote"}, ErrorKind::missing_command, "a command is missing");
    fail(parser, {"-r", "build"}, ErrorKind::unknown_option, "unknown option '-r'");
    fail(parser, {"bulid"}, ErrorKind::unknown_command, "unknown command 'bulid'; did you mean 'build'?");
    fail(parser, {"xyzzy"}, ErrorKind::unknown_command, "unknown command 'xyzzy'");
    fail(parser, {"build", "x"}, ErrorKind::unexpected_argument, "unexpected argument 'x'");
    fail(parser, {"remote", "add"}, ErrorKind::missing_argument, "the argument <name> is missing");
    test::check(*parse(parser, {}) == Outcome::help);
    test::check(*parse(parser, {"remote", "--help"}) == Outcome::help);
    test::equal(parser.help(), "Other places\n\nUsage: tool remote [options] <command>\n\n"
                               "Commands:\n  add  One more\n\n"
                               "Options:\n  -q, --quiet    Show less\n  -h, --help     Show this text\n"
                               "  -V, --version  Show the version\n");
}};

static test::Case similar{"similar names", [] {
    bool flag = false;
    Parser parser("x");
    parser.flag("--recursive", flag, "");
    parser.flag("--ignore-case", flag, "");
    for (auto [wrong, right] : std::initializer_list<Str[2]>{
             {"--recursiv", "recursive"}, {"--recurisve", "recursive"}, {"--ignorecase", "ignore-case"},
             {"--hlep", "help"}})
        fail(parser, {wrong}, ErrorKind::unknown_option,
             fmt::format("unknown option '{}'; did you mean '--{}'?", wrong, right));
    fail(parser, {"--recursiv=5"}, ErrorKind::unknown_option,
         "unknown option '--recursiv'; did you mean '--recursive'?");
    for (Str wrong : std::initializer_list<Str>{"--x", "--zzzzzzzzz", "--version", "---", "--=", "-x"})
        fail(parser, {wrong}, ErrorKind::unknown_option,
             fmt::format("unknown option '{}'", wrong == "--=" ? Str("--") : wrong));
}};

static test::Case built_in{"--help and --version", [] {
    Parser parser("x");
    test::check(*parse(parser, {"--help"}) == Outcome::help);
    test::check(*parse(parser, {"-h"}) == Outcome::help);
    test::check(!parse(parser, {"-V"}) && !parse(parser, {"--version"}));
    test::check(!parse(parser, {"--help=x"}));
    test::check(!parse(parser, {"--", "-h"}));
    parser.version("1");
    test::check(*parse(parser, {"-V"}) == Outcome::version);
    test::check(*parse(parser, {"--version"}) == Outcome::version);
    // They come before everything that is missing, but not before a mistake.
    String file, host;
    parser.argument("<file>", file);
    test::check(*parse(parser, {"-h"}) == Outcome::help);
    test::check(!parse(parser, {"-x", "-h"}));
    // The program can use the letter.
    parser.option("-h, --host <name>", host, "Where");
    succeed(parser, {"-hx", "y"});
    test::equal(host, "x");
    test::check(text::contains(parser.help(), "\n      --help         Show this text\n"));
}};

static test::Case help{"the help text", [] {
    bool flag = false;
    u32 number = 4;
    String empty, text("abc");
    int level = 6;
    Vec<String> files;
    Parser parser("pack", "Compresses files, one after the other, and writes them somewhere.");
    parser.flag("-f, --force", flag, "Replace files");
    parser.flag("-x", flag, "");
    parser.option("-j, --threads <n>", number, "How many at once");
    parser.option("--empty <text>", empty, "Nothing");
    parser.option("--text <text>", text, "");
    parser.option("--level <level>", cli::choice(level, {{"fast", 1}, {"good", 6}}),
                  "Quality");
    parser.option("--a-name-that-is-much-too-long <value>", empty, "On its own line");
    parser.argument("[<file>...]", files, "What to compress. Without any, reads standard input, and "
                                          "writes the result to standard output.");
    parser.notes("The status is 0.\n  And so on.");
    test::equal(parser.help(60), R"(Compresses files, one after the other, and writes them
somewhere.

Usage: pack [options] [<file>...]

Arguments:
  <file>  What to compress. Without any, reads standard
          input, and writes the result to standard output.

Options:
  -f, --force          Replace files
  -x
  -j, --threads <n>    How many at once (normally 4)
      --empty <text>   Nothing
      --text <text>    (normally abc)
      --level <level>  Quality: fast or good (normally good)
      --a-name-that-is-much-too-long <value>
                       On its own line
  -h, --help           Show this text

The status is 0.
  And so on.
)");
    (void)parser.help(0);  // only wraps everywhere
}};

static test::Case mistakes{"mistakes in the program", [] {
    static bool flag;
    static String text;
    static Vec<String> list;
    for (Str names : std::initializer_list<Str>{"", "q", "-", "--", "-qq", "-q,--quiet", "--quiet, -q", "-q, -r",
                                                "--a, --b", "---a", "-\u00e9", "--a b", "-q, ", "--a=b"})
        test::panics([&] { Parser("x").flag(names, flag, ""); }, "must have a form");
    for (Str names : std::initializer_list<Str>{"-o", "-o file", "-o <>", "<file>", "-o  <file>"})
        test::panics([&] { Parser("x").option(names, text, ""); }, "must have a form");
    for (Str name : std::initializer_list<Str>{"", "file", "<file", "[<file>", "<file>..", "[file]", "<a b>"})
        test::panics([&] { Parser("x").argument(name, list); }, "must have a form");
    test::panics([] { Parser("x").argument("<file>...", text); }, "needs a Vec or a function");
    test::panics([] {
        Parser p("x");
        p.flag("-q, --quiet", flag, "");
        p.flag("-r, --quiet", flag, "");
    }, "exists already");
    test::panics([] {
        Parser p("x");
        p.command("a", "").flag("-q", flag, "");
        p.flag("-q", flag, "");
    }, "exists already");
    test::panics([] {
        Parser p("x");
        p.flag("-q", flag, "");
        p.command("a", "").flag("-q", flag, "");
    }, "exists already");
    test::panics([] {
        Parser p("x");
        p.argument("[<a>]", text);
        p.argument("<b>", text);
    }, "cannot follow");
    test::panics([] {
        Parser p("x");
        p.argument("<a>...", list);
        p.argument("[<b>]", text);
    }, "nothing can follow");
    test::panics([] {
        Parser p("x");
        p.argument("<a>", text);
        p.command("b", "");
    }, "has no commands");
    test::panics([] {
        Parser p("x");
        p.command("b", "");
        p.argument("<a>", text);
    }, "has no arguments");
    test::panics([] {
        Parser p("x");
        p.command("b", "");
        p.command("b", "");
    }, "exists already");
    test::panics([] { Parser("x").command("-b", ""); }, "the name of a command");
}};
