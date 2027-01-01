#include "lock.hpp"
#include "test.hpp"

TEST(lock_round_trip) {
    Lock lock{{"color 0.3.0", "io 0.1.0"},
              {{.name = "color",
                .version = {0, 3, 0},
                .git = "https://x/\"y\".git",
                .tag = "v0.3.0",
                .commit = std::string(40, 'a')},
               {.name = "io", .version = {0, 1, 2}, .checksum = "sha256:00"}}};
    std::string text = format_lock(lock);
    auto parsed = parse_lock(text, "f");
    CHECK(parsed && parsed->packages.size() == 2 && parsed->requirements.size() == 2);
    CHECK_EQUAL(format_lock(*parsed), text);
}

TEST(lock_errors) {
    CHECK_EQUAL(parse_lock("format = 2\n", "f").error().message,
                "this version of cxx does not know the format of cxx.lock");
    CHECK(!parse_lock("", "f"));
    CHECK_EQUAL(parse_lock("format = 1\n[[package]]\nname = \"a\"\nversion = \"0.1.0\"\n", "f")
                    .error()
                    .message,
                "this entry is not complete");
    CHECK(!parse_lock("format = 1\n[[package]]\nname = \"a\"\nversion = \"0.1.0\"\ngit = \"u\"\n"
                      "tag = \"t\"\ncommit = \"--upload-pack=x\"\n",
                      "f"));
    CHECK(!parse_lock("format = 1\n<<<<<<< HEAD\n", "f"));
}
