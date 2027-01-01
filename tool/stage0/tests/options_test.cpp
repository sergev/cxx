#include "options.hpp"
#include "test.hpp"

TEST(valid_command_lines) {
    CHECK(parse_options({})->command == Command::help);
    CHECK(parse_options({"--version"})->command == Command::version);
    CHECK(parse_options({"build", "--help"})->command == Command::help);

    auto create = parse_options({"new", "--lib", "greet"});
    CHECK(create && create->command == Command::create && create->library);
    CHECK_EQUAL(create->name, "greet");

    auto run = parse_options({"run", "--release", "--", "--release", "--", "x"});
    CHECK(run && run->release && run->arguments.size() == 3);
    CHECK_EQUAL(run->arguments[1], "--");
    CHECK(!parse_options({"build"})->release);

    auto test = parse_options({"test", "--release", "name"});
    CHECK(test && test->command == Command::test && test->release);
    CHECK_EQUAL(test->name, "name");
    CHECK(parse_options({"test"})->name.empty());

    auto features = parse_options({"build", "--features", "a,b"});
    CHECK(features && features->features.size() == 2 && features->features[1] == "b");
    CHECK(!parse_options({"build", "--features"}));
}

TEST(wrong_command_lines) {
    CHECK_EQUAL(parse_options({"biuld"}).error().message, "unknown command 'biuld'");
    CHECK_EQUAL(parse_options({"build", "--lib"}).error().message,
                "unknown option '--lib' for 'cxx build'");
    CHECK_EQUAL(parse_options({"run", "x"}).error().message, "unexpected argument 'x'");
    CHECK(!parse_options({"new"}));
    CHECK(!parse_options({"new", "a", "b"}));
    CHECK(!parse_options({"build", "--"}));
    CHECK(!parse_options({"test", "a", "b"}));
}
