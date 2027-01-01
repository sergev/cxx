import core;
import cxx;
import test;

using namespace cxx;

static test::Case format{"describe", [] {
    test::equal(describe(Error("bad"), "/a"), "error: bad\n");
    test::equal(describe(Error("bad", "/a/b/cxx.toml", 7), "/a"), "b/cxx.toml:7: error: bad\n");
    test::equal(describe(Error("bad", "/ab/cxx.toml"), "/a"), "/ab/cxx.toml: error: bad\n");
    test::equal(describe(Error("bad", "/work/b/x"), "/work/a"), "../b/x: error: bad\n");
    test::equal(describe(Error("bad", "", 0, "try this"), "/a"), "error: bad\nnote: try this\n");
}};
