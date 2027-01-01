import core;
import cxx;
import test;
import text;

using namespace cxx;

static test::Case round_trip{"reading and writing cxx.lock", [] {
    Lock lock;
    lock.requirements = strings({"color 0.3.0", "io 0.1.0"});
    lock.packages.push({.name = String("color"),
                        .version = {0, 3, 0},
                        .git = String("https://x/\"y\".git"),
                        .tag = String("v0.3.0"),
                        .commit = String("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa")});
    lock.packages.push({.name = String("io"), .version = {0, 1, 2}, .checksum = String("sha256:00")});
    String text = format_lock(lock);
    auto parsed = *parse_lock(text, "f");
    test::check(parsed.packages.size() == 2 && parsed.requirements == lock.requirements);
    test::equal(format_lock(parsed), text);
}};

static test::Case errors{"errors in cxx.lock", [] {
    test::equal(parse_lock("format = 2\n", "f").error().message,
                "this version of cxx does not know the format of cxx.lock");
    Str entry = "format = 1\n[[package]]\nname = \"a\"\nversion = \"0.1.0\"\n";
    test::equal(parse_lock(entry, "f").error().message, "this entry is not complete");
    for (Str text : std::initializer_list<Str>{"", "format = 1\n<<<<<<< HEAD\n", "format = 1\nx = []\n"})
        test::check(!parse_lock(text, "f"));
    test::check(!parse_lock(text::concat(entry, "git = \"u\"\ntag = \"t\"\ncommit = \"--upload-pack=x\"\n"), "f"));
}};
