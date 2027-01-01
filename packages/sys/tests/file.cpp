import core;
import sys;
import test;

using namespace core;
using sys::ErrorKind, sys::OpenMode;

// Tests run in the package directory, where build/ exists.
static constexpr Str path = "build/sys-test.tmp", other_path = "build/sys-test2.tmp";

static Str read_all(sys::Handle file, Span<u8> buffer) {
    usize size = 0;
    while (usize n = *sys::read(file, buffer.slice_from(size)))
        size += n;
    return {reinterpret_cast<const char*>(buffer.data()), size};
}

static test::Case write_and_read{"write and read a file", [] {
    u8 buffer[100];
    auto file = *sys::open(path, OpenMode::write);
    test::equal(*sys::write(file, bytes_of("hello")), 5u);
    *sys::close(file);

    file = *sys::open(path, OpenMode::append);
    test::equal(*sys::write(file, bytes_of(" world")), 6u);
    *sys::close(file);

    file = *sys::open(path, OpenMode::update);
    test::equal(read_all(file, buffer), "hello world");
    test::equal(*sys::seek(file, -5, sys::SeekFrom::end), 6u);
    test::equal(*sys::write(file, bytes_of("W")), 1u);
    test::equal(*sys::seek(file, -1, sys::SeekFrom::current), 6u);
    test::equal(read_all(file, buffer), "World");
    test::equal(sys::metadata(file)->size, 11u);
    test::check(!sys::is_terminal(file));
    *sys::close(file);

    file = *sys::open(path, OpenMode::write);
    test::equal(sys::metadata(file)->size, 0u);
    *sys::close(file);
    *sys::remove_file(path);
}};

static test::Case directories{"directories and metadata", [] {
    i64 before = sys::wall_clock();
    *sys::make_directory(path);
    test::check(sys::metadata(path)->kind == sys::FileKind::directory);
    test::check(sys::make_directory(path).error() == ErrorKind::already_exists);
    *sys::rename(path, other_path);
    test::check(sys::metadata(path).error() == ErrorKind::not_found);
    auto data = *sys::link_metadata(other_path);
    i64 day = i64(24) * 3600 * 1'000'000'000;
    test::check(data.modified > before - day && data.modified < before + day);
    *sys::remove_directory(other_path);

    test::check(sys::metadata("cxx.toml")->kind == sys::FileKind::file);
    test::check(!sys::metadata("cxx.toml")->executable);
    test::check(sys::metadata(sys::argument(0))->executable);
}};

static test::Case failures{"errors of file operations", [] {
    test::check(sys::open("no/such/file", OpenMode::read).error() == ErrorKind::not_found);
    test::check(sys::open("cxx.toml", OpenMode::create_new).error() == ErrorKind::already_exists);
    test::check(sys::open("cxx.toml/x", OpenMode::read).error() == ErrorKind::not_directory);
    test::check(sys::open("build", OpenMode::write).error() == ErrorKind::is_directory);
    test::check(sys::open("", OpenMode::read).error() == ErrorKind::invalid_input);
    test::check(sys::open("a\0b", OpenMode::read).error() == ErrorKind::invalid_input);
    test::check(sys::remove_directory("build").error() == ErrorKind::directory_not_empty);
    test::check(!sys::read(sys::Handle{999}, {}));
    test::check(!sys::close(sys::Handle{999}));
    static char long_path[5000];
    for (char& c : long_path)
        c = 'x';
    test::check(sys::metadata(Str(long_path, 5000)).error() == ErrorKind::invalid_input);
    test::equal(sys::Error(ErrorKind::not_found).message(), "file not found");
}};
