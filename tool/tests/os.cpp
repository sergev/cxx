import core;
import cxx;
import fs;
import test;
import text;

using namespace cxx;
namespace os = cxx::os;

static test::Case capturing{"capture and run", [] {
    auto r = *os::capture("/bin/sh", strings({"-c", "echo out; echo err >&2; exit 3"}));
    test::equal(r.status, 3);
    test::equal(r.out, "out\n");
    test::equal(r.err, "err\n");
    test::equal(os::capture("/bin/sh", strings({"-c", "pwd; echo $PWD"}), "/")->out, "/\n/\n");
    test::equal(os::capture("/no/such/program", {}).error().message,
                "cannot run '/no/such/program': file not found");
    test::equal(*os::run("/bin/sh", strings({"-c", "exit 5"})), 5);
    test::equal(*os::run("/bin/sh", strings({"-c", "kill -9 $$"})), 137);
}};

static test::Case files{"files", [] {
    auto temporary = *fs::TemporaryDirectory::create();
    auto in = [&](Str name) { return temporary.join(name); };
    *os::make_directories(in("a/b"));
    test::check(!os::make_new_directory(in("a")));
    *os::write_file(in("a/b/z"), "one");
    *os::write_file(in("a/b/z"), "two");
    *os::write_file(in("a.c"), "");
    *os::write_file(in(".hidden"), "");
    test::equal(*os::read_text(in("a/b/z")), "two");
    test::equal(text::join(*os::list_files(temporary.path()), " "), "a.c a/b/z");
    test::equal(os::read_text(in("x")).error().message,
                text::concat("cannot read '", in("x"), "': file not found"));
    test::check(!os::write_file(in("x/y"), ""));
    *os::remove_file(in("a.c"));
    *os::remove_file(in("a.c"));
    { auto lock = *os::lock_file(in("lock")); }
    *os::remove_tree(in("a"));
    *os::remove_tree(in("a"));
    test::equal(os::list_files(temporary.path())->size(), 1u);
    test::check(os::is_executable("/bin/sh") && !os::is_executable("/bin") && !os::is_executable(in("lock")));
}};
