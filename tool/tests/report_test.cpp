#include "report.hpp"
#include "test.hpp"

TEST(error_format) {
    CHECK_EQUAL(describe({"bad"}, "/a"), "error: bad\n");
    CHECK_EQUAL(describe({"bad", "/a/b/cxx.toml", 7}, "/a"), "b/cxx.toml:7: error: bad\n");
    CHECK_EQUAL(describe({"bad", "/ab/cxx.toml"}, "/a"), "/ab/cxx.toml: error: bad\n");
    CHECK_EQUAL(describe({"bad", "/work/b/x"}, "/work/a"), "../b/x: error: bad\n");
    CHECK_EQUAL(describe({"bad", "", 0, "try this"}, "/a"), "error: bad\nnote: try this\n");
}
