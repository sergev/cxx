#include "test.hpp"
#include "version.hpp"

TEST(version_syntax) {
    CHECK_EQUAL(parse_version("1.20.3", 3)->text(), "1.20.3");
    CHECK_EQUAL(parse_version("1", 1)->text(), "1.0.0");
    CHECK_EQUAL(parse_version("0.1", 1)->text(), "0.1.0");
    CHECK(parse_version("999999999.0.0", 3));
    CHECK(!parse_version("1.2", 3));
    for (auto text : {"", ".", "1.", "1..2", "1.2.3.4", "1.2.3.", "01.0.0", "1.x", "-1.0.0", " 1.0.0",
                      "1.0.0-beta", "1000000000.0.0"})
        CHECK(!parse_version(text, 1));
}

TEST(version_rules) {
    auto accepts_text = [](const char* requirement, const char* version) {
        return accepts(*parse_version(requirement, 1), *parse_version(version, 3));
    };
    CHECK(accepts_text("1.2", "1.2.0") && accepts_text("1.2", "1.9.5"));
    CHECK(!accepts_text("1.2", "1.1.9") && !accepts_text("1.2", "2.0.0"));
    CHECK(accepts_text("0.1.3", "0.1.4") && !accepts_text("0.1.3", "0.1.2"));
    CHECK(!accepts_text("0.1", "0.2.0") && !accepts_text("0.1", "1.0.0"));
    CHECK(accepts_text("0", "0.0.5") && !accepts_text("0", "0.1.0"));
    CHECK(*parse_version("0.10", 1) > *parse_version("0.9.9", 1));
}
