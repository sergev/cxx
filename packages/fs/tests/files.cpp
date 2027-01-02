import algo;
import collections;
import core;
import fs;
import io;
import test;
import text;
import time;

using core::Str, core::u8, core::usize;
using collections::Vec;
using io::ErrorKind;
using text::String;

static fs::TemporaryDirectory scratch() {
    return *fs::TemporaryDirectory::create();
}

static test::Case whole{"whole files", [] {
    auto dir = scratch();
    String path = dir.join("file");
    *fs::write_text(path, "h\u00e9llo");
    test::equal(*fs::read_text(path), "h\u00e9llo");
    test::equal(fs::read_bytes(path)->size(), 6u);
    *fs::replace_text(path, "new");
    test::equal(*fs::read_text(path), "new");
    test::equal(fs::list(dir.path())->size(), 1u);  // no temporary file is left

    Vec<u8> large;
    for (usize i = 0; i < 200000; i++)
        large.push(static_cast<u8>(i * 7 / 5));
    *fs::write_bytes(path, large);
    test::check(*fs::read_bytes(path) == large);
    test::check(fs::read_text(path).error().is_invalid_text());
    *fs::set_executable(path, true);
    String copy = dir.join("copy");
    *fs::copy_file(path, copy);
    test::check(*fs::read_bytes(copy) == large && fs::metadata(copy)->is_executable);

    test::check(fs::read_text(dir.join("none")).error().is(ErrorKind::not_found));
    test::check(fs::read_bytes(dir.path()).error().is(ErrorKind::is_directory));
    test::check(fs::replace_text(dir.path(), "x").error().is(ErrorKind::is_directory));
    test::equal(fs::list(dir.path())->size(), 2u);
}};

static test::Case opened{"File", [] {
    auto dir = scratch();
    String path = dir.join("log");
    {
        auto file = *fs::File::create_new(path);
        *file.print("line {}\n", 1);
    }
    test::check(fs::File::create_new(path).error().is(ErrorKind::already_exists));
    {
        auto file = *fs::File::open_append(path);
        *file.write_text("line 2\n");
        *file.sync();
        *file.close();
        test::panics([&] { (void)file.write_text("x"); }, "the File is closed");
    }
    auto file = *fs::File::open(path);
    *file.lock();
    io::BufferedReader reader(file);
    String line;
    int count = 0;
    while (*reader.read_line(line))
        test::equal(line, count++ == 0 ? Str("line 1") : Str("line 2"));
    test::equal(count, 2);

    file = *fs::File::open_update(path);
    test::equal(*file.seek(-2, fs::SeekFrom::end), 12u);
    *file.write_text("3");
    *file.seek(0);
    test::equal(*file.read_text(), "line 1\nline 3\n");
    test::equal(file.metadata()->size, 14u);
    test::check(time::Timestamp::now() - file.metadata()->modified < time::hours(1));
    *file.set_size(6);
    *file.seek(0);
    test::equal(*file.read_text(), "line 1");
    *file.set_size(8);
    *file.seek(0);
    test::equal(*file.read_text(), Str("line 1\0\0", 8));
    test::check(file.set_size(core::max_of<core::u64>).error().is(io::ErrorKind::invalid_input));
}};

static test::Case directories{"directories", [] {
    auto dir = scratch();
    *fs::make_directories(dir.join("a/b/c"));
    *fs::make_directories(dir.join("a/b/c"));
    *fs::write_text(dir.join("a/b/file"), "");
    *fs::write_text(dir.join("a/b.txt"), "");
    *fs::write_text(dir.join(".hidden"), "");
    *fs::make_link("a", dir.join("link"));

    String names;
    for (auto& entry : *fs::list_tree(dir.path()))
        names.append(text::concat(entry.name, " "));
    test::equal(names, ".hidden a a/b a/b/c a/b/file a/b.txt link ");
    auto top = *fs::list(dir.path());
    test::equal(top.size(), 3u);
    test::check(top[1].kind == fs::FileKind::directory && top[2].kind == fs::FileKind::link);

    test::check(fs::make_directory(dir.join("a")).error().is(ErrorKind::already_exists));
    test::check(fs::make_directories(dir.join("a/b.txt")).error().is(ErrorKind::already_exists));
    test::check(fs::make_directories(dir.join("a/b.txt/x")).error().is(ErrorKind::not_directory));
    test::check(fs::remove_directory(dir.join("a")).error().is(ErrorKind::directory_not_empty));
    *fs::remove_tree(dir.join("link"));
    test::check(fs::is_directory(dir.join("a")));  // only the link is gone
    *fs::rename(dir.join("a"), dir.join("z"));
    *fs::remove_tree(dir.join("z"));
    *fs::remove_tree(dir.join("z"));
    test::equal(fs::list(dir.path())->size(), 1u);
    test::check(fs::list(dir.join("z")).error().is(ErrorKind::not_found));
}};

static test::Case links{"links and real_path", [] {
    auto dir = scratch();
    String top = *fs::real_path(dir.path());
    *fs::make_directories(dir.join("x/y"));
    *fs::write_text(dir.join("x/file"), "1");
    *fs::make_link("x/y", dir.join("relative"));
    *fs::make_link(fs::join(top, "relative"), dir.join("absolute"));
    *fs::make_link("circle", dir.join("circle"));
    test::equal(*fs::read_link(dir.join("relative")), "x/y");
    test::equal(*fs::real_path(dir.join("absolute/../file")), fs::join(top, "x/file"));
    test::equal(*fs::real_path(dir.join("./x//y/")), fs::join(top, "x/y"));
    test::equal(*fs::real_path("/"), "/");
    test::check(fs::real_path(dir.join("circle")).error().is(ErrorKind::too_many_links));
    test::check(fs::real_path(dir.join("none")).error().is(ErrorKind::not_found));
    test::check(!fs::exists(dir.join("circle")) && bool(fs::link_metadata(dir.join("circle"))));
    test::check(fs::exists(dir.join("relative")) && !fs::is_file(dir.join("relative")));
    test::equal(*fs::absolute_path("/a"), "/a");
    test::check(text::ends_with(*fs::absolute_path("a"), "/fs/a"));
}};

static test::Case temporary{"temporary files and directories", [] {
    String path, kept;
    {
        auto dir = scratch();
        path = String(dir.path());
        auto file = *fs::TemporaryFile::create_in(dir.path());
        *file.file().write_text("abc");
        *file.file().seek(0);
        test::equal(*file.file().read_text(), "abc");
        *file.keep_as(dir.join("final"));
        test::equal(*fs::read_text(dir.join("final")), "abc");
        auto other = *fs::TemporaryDirectory::create_in(dir.path());
        other = *fs::TemporaryDirectory::create_in(dir.path());
        test::equal(fs::list(dir.path())->size(), 2u);
    }
    test::check(!fs::exists(path));
    kept = scratch().keep();
    test::check(fs::is_directory(kept));
    *fs::remove_tree(kept);
}};

static test::Case locks{"only one File has the lock", [] {
    auto directory = fs::TemporaryDirectory::create();
    String path = fs::join(directory->path(), "lock");
    auto first = *fs::File::create(path), second = *fs::File::open(path);
    test::check(*first.try_lock());
    test::check(!*second.try_lock());
    *first.close();
    test::check(*second.try_lock());
}};
