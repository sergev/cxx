import core;
import cxx;
import fmt;
import test;

using namespace cxx;

static test::Case syntax{"parse_version", [] {
    test::equal(fmt::format("{}", *parse_version("1.20.3", 3)), "1.20.3");
    test::equal(fmt::format("{}", *parse_version("1", 1)), "1.0.0");
    test::equal(fmt::format("{}", *parse_version("0.1", 1)), "0.1.0");
    test::check(bool(parse_version("999999999.0.0", 3)));
    test::check(!parse_version("1.2", 3));
    for (Str text : std::initializer_list<Str>{"", ".", "1.", "1..2", "1.2.3.4", "1.2.3.", "01.0.0",
                                               "1.x", "-1.0.0", "+1.0.0", " 1.0.0", "1.0.0-beta",
                                               "1000000000.0.0"})
        test::check(!parse_version(text, 1));
}};

static test::Case rules{"accepts", [] {
    auto accepts_text = [](Str requirement, Str version) {
        return accepts(*parse_version(requirement, 1), *parse_version(version, 3));
    };
    test::check(accepts_text("1.2", "1.2.0") && accepts_text("1.2", "1.9.5"));
    test::check(!accepts_text("1.2", "1.1.9") && !accepts_text("1.2", "2.0.0"));
    test::check(accepts_text("0.1.3", "0.1.4") && !accepts_text("0.1.3", "0.1.2"));
    test::check(!accepts_text("0.1", "0.2.0") && !accepts_text("0.1", "1.0.0"));
    test::check(accepts_text("0", "0.0.5") && !accepts_text("0", "0.1.0"));
    test::check(*parse_version("0.10", 1) > *parse_version("0.9.9", 1));
}};
