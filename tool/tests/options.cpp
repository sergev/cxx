import core;
import cxx;
import test;
import text;

using namespace cxx;

static Result<Options> parse(std::initializer_list<Str> arguments) {
    return parse_options(Vec<Str>(arguments));
}

static test::Case valid{"valid command lines", [] {
    test::check(parse({})->command == Command::help);
    test::check(parse({"--version"})->command == Command::version);
    test::check(parse({"build", "--help"})->command == Command::help);
    test::check(text::contains(parse({})->help, "  build    Compile the package"));
    for (auto& arguments : {Vec<Str>{"build", "--help"}, Vec<Str>{"help", "build"}, Vec<Str>{"build", "-h"}})
        test::check(text::contains(parse_options(arguments)->help, "Usage: cxx build [options]\n"));

    auto create = *parse({"new", "--lib", "greet"});
    test::check(create.command == Command::create && create.library);
    test::equal(create.name, "greet");

    auto run = *parse({"run", "--release", "--", "--release", "--", "x"});
    test::check(run.release && run.arguments == strings({"--release", "--", "x"}));
    test::check(!parse({"build"})->release);
    test::equal(parse({"run", "--example", "sum"})->example, "sum");

    auto tests = *parse({"test", "--release", "name"});
    test::check(tests.command == Command::test && tests.release);
    test::equal(tests.name, "name");
    test::check(parse({"test"})->name.is_empty());
    auto add = *parse({"add", "io", "--dev", "text@0.1"});
    test::check(add.command == Command::add && add.dev);
    test::check(add.packages == strings({"io", "text@0.1"}));
    test::equal(parse({"tree", "io"})->name, "io");
    test::check(parse({"check", "--features", "a"})->features == strings({"a"}));
    test::check(parse({"clean"})->command == Command::clean);
    test::check(parse({"install", "a", "b@1"})->packages == strings({"a", "b@1"}));
    test::check(parse({"test", "--sanitize", "undefined,address"})->sanitizers ==
                strings({"address", "undefined"}));
    test::check(parse({"update"})->packages.is_empty());
    test::check(parse({"remove", "io"})->packages == strings({"io"}));
    test::check(parse({"build", "--features", "a,b"})->features == strings({"a", "b"}));
}};

static test::Case wrong{"wrong command lines", [] {
    auto check = [](std::initializer_list<Str> arguments, Str message, Str note) {
        auto options = parse(arguments);
        test::equal(options.error().message, message);
        test::equal(options.error().note, note);
    };
    check({"biuld"}, "unknown command 'biuld'; did you mean 'build'?",
          "'cxx --help' shows what is possible");
    check({"build", "--lib"}, "unknown option '--lib'", "'cxx build --help' shows what is possible");
    for (auto arguments : {std::initializer_list<Str>{"run", "x"}, {"run", "x", "--", "y"}})
        check(arguments, "unexpected argument 'x'", "put arguments for the program after '--'");
    check({"test", "--sanitize", "address,thread"},
          "wrong value 'address,thread' for '--sanitize': address and thread do not work together",
          "'cxx test --help' shows what is possible");
    for (auto& arguments : std::initializer_list<Vec<Str>>{
             {"new"}, {"new", "a", "b"}, {"test", "a", "b"}, {"build", "--features"},
             {"build", "--features", "--release"}, {"run", "--example"}, {"run", "--example", "--release"}, {"build", "--features", "a,,b"}, {"add"}, {"add", "--dev"}, {"remove", "--dev", "a"}, {"check", "--release"}, {"clean", "a"}, {"install"}, {"build", "--sanitize"},
             {"build", "--sanitize", "memory"}, {"run", "--sanitize", "address,thread"},
             {"check", "--sanitize", "address"}})
        test::check(!parse_options(arguments));
}};
