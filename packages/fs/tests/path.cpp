import core;
import fs;
import test;

using core::none, core::Str;

static test::Case joining{"join", [] {
    test::equal(fs::join("a", "b"), "a/b");
    test::equal(fs::join("a/", "b/c"), "a/b/c");
    test::equal(fs::join("/", "b"), "/b");
    test::equal(fs::join("a", "/b"), "/b");
    test::equal(fs::join("", "b"), "b");
    test::equal(fs::join("a", ""), "a");
}};

static test::Case parts{"parent, file_name, stem and extension", [] {
    struct {
        Str path;
        core::Option<Str> parent;
        Str name, stem;
        core::Option<Str> extension;
    } cases[] = {
        {"a/b.txt", Str("a"), "b.txt", "b", Str("txt")},
        {"/a", Str("/"), "a", "a", none},
        {"a", Str("."), "a", "a", none},
        {"a/b/", Str("a"), "b", "b", none},
        {"a//b", Str("a"), "b", "b", none},
        {"/", none, "", "", none},
        {"", none, "", "", none},
        {"x.tar.gz", Str("."), "x.tar.gz", "x.tar", Str("gz")},
        {"d.d/.profile", Str("d.d"), ".profile", ".profile", none},
        {"a.", Str("."), "a.", "a", Str("")},
        {"a/..", Str("a"), "..", "..", none},
    };
    for (auto& c : cases) {
        test::equal(fs::parent(c.path), c.parent);
        test::equal(fs::file_name(c.path), c.name == "" && c.path == "/" ? Str("") : c.name);
        test::equal(fs::stem(c.path), c.stem);
        test::equal(fs::extension(c.path), c.extension);
    }
}};

static test::Case normal{"normalize", [] {
    for (auto [path, result] : std::initializer_list<Str[2]>{
             {"a/b", "a/b"}, {"./a//b/", "a/b"}, {"a/../b", "b"}, {"a/b/../..", "."},
             {"../a", "../a"}, {"../../a/..", "../.."}, {"/..", "/"}, {"/a/../../b", "/b"},
             {"", "."}, {"/", "/"}, {"//a", "/a"}, {"a/..", "."}, {"/a/..", "/"}})
        test::equal(fs::normalize(path), result);
}};
