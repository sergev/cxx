#include "os.hpp"
#include "path.hpp"
#include "test.hpp"

TEST(path_operations) {
    CHECK_EQUAL(path::join("a", "b"), "a/b");
    CHECK_EQUAL(path::join("a/", "b"), "a/b");
    CHECK_EQUAL(path::join("", "b"), "b");
    CHECK_EQUAL(path::join("a", "/b"), "/b");
    CHECK_EQUAL(path::parent("a/b/c"), "a/b");
    CHECK_EQUAL(path::parent("a"), ".");
    CHECK_EQUAL(path::parent("/a"), "/");
    CHECK_EQUAL(path::filename("a/b.c"), "b.c");
    CHECK_EQUAL(path::filename("b.c"), "b.c");
    CHECK_EQUAL(path::relative("/a/b", "/a/b/c"), "c");
    CHECK_EQUAL(path::relative("/a/b", "/a/bc/d"), "../bc/d");
    CHECK_EQUAL(path::relative("/a/b", "/a/b"), ".");
    CHECK_EQUAL(path::relative("/a/b", "/"), "../..");
    CHECK_EQUAL(path::relative("/a", "/a/b/../c/d"), "c/d");
}

TEST(capture_output) {
    auto r = os::capture({"/bin/sh", "-c", "echo out; echo err >&2; exit 3"});
    CHECK(r);
    CHECK(r->status == 3);
    CHECK_EQUAL(r->out, "out\n");
    CHECK_EQUAL(r->err, "err\n");
}

TEST(capture_large_output_on_both_streams) {
    auto r = os::capture({"/bin/sh", "-c",
                          "i=0; while [ $i -lt 20000 ]; do echo 0123456789; echo 0123456789 >&2; "
                          "i=$((i+1)); done"});
    CHECK(r);
    CHECK(r->out.size() == 220000);
    CHECK(r->err.size() == 220000);
}

TEST(process_status) {
    CHECK(*os::run({"/bin/sh", "-c", "exit 5"}) == 5);
    CHECK(*os::run({"/bin/sh", "-c", "kill -9 $$"}) == 137);
    CHECK_EQUAL(os::capture({"/bin/sh", "-c", "pwd"}, "/")->out, "/\n");
    CHECK(os::capture({"/no/such/program"})->status == 127);
}

TEST(files) {
    auto made = os::capture({"/usr/bin/mktemp", "-d"});
    CHECK(made && made->status == 0 && made->out.size() > 1);
    if (!made || made->out.size() <= 1)
        return;
    std::string dir = made->out.substr(0, made->out.size() - 1);
    CHECK(os::make_directories(dir + "/a/b"));
    CHECK(os::make_directories(dir + "/a/b"));
    CHECK(!os::make_new_directory(dir + "/a"));
    CHECK(os::write_file(dir + "/a/b/z", "one"));
    CHECK(os::write_file(dir + "/a/b/z", "two"));
    CHECK(os::write_file(dir + "/c", ""));
    CHECK(os::write_file(dir + "/.hidden", ""));
    CHECK_EQUAL(*os::read_file(dir + "/a/b/z"), "two");
    auto files = os::list_files(dir);
    CHECK(files && files->size() == 2 && (*files)[0] == "a/b/z" && (*files)[1] == "c");
    CHECK(!os::read_file(dir + "/missing"));
    CHECK(!os::write_file(dir + "/missing/x", ""));
    for (auto name : {"/c", "/.hidden", "/a/b/z"})
        CHECK(os::remove_file(dir + name));
    CHECK(!os::exists(dir + "/c"));
    CHECK(*os::run({"/bin/rmdir", dir + "/a/b", dir + "/a", dir}) == 0);
}
