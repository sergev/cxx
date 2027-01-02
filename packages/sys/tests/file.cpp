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
    test::check(!sys::metadata("cxx.toml")->is_executable);
    test::check(sys::metadata(sys::argument(0))->is_executable);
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

static test::Case listing{"reading a directory", [] {
    (void)sys::remove_directory(path);
    *sys::make_directory(path);
    auto count = [] {
        usize entries = 0, size = 0;
        auto directory = *sys::open_directory(path);
        while (auto entry = *sys::read_directory(directory)) {
            entries++;
            size += entry->name.size();
            bool is_directory = entry->name[0] == 'd', is_link = entry->name[0] == 'l';
            test::check(entry->kind == (is_directory ? sys::FileKind::directory
                                        : is_link    ? sys::FileKind::link
                                                     : sys::FileKind::file));
        }
        sys::close_directory(directory);
        test::equal(size, entries * 5);
        return entries;
    };
    test::equal(count(), 0u);
    static constexpr Str folder = "build/sys-test.tmp/d0000", link = "build/sys-test.tmp/l0000";
    *sys::make_directory(folder);
    *sys::make_link("nowhere", link);
    // enough files for several calls of the system
    constexpr usize files = 3000;
    char name[] = "build/sys-test.tmp/f0000";
    auto for_all = [&](auto function) {
        for (usize i = 0; i < files; i++) {
            for (usize k = 0, n = i; k < 4; k++, n /= 10)
                name[sizeof name - 2 - k] = static_cast<char>('0' + n % 10);
            function(Str(name, sizeof name - 1));
        }
    };
    for_all([](Str file) { *sys::close(*sys::open(file, OpenMode::create_new)); });
    test::equal(count(), files + 2);
    for_all([](Str file) { *sys::remove_file(file); });
    *sys::remove_file(link);
    *sys::remove_directory(folder);
    *sys::remove_directory(path);
    test::check(sys::open_directory("no/such").error() == ErrorKind::not_found);
    test::check(sys::open_directory("cxx.toml").error() == ErrorKind::not_directory);
}};

static test::Case links{"links, permissions and the current directory", [] {
    char buffer[4096];
    (void)sys::remove_file(path);
    *sys::make_link("../cxx.toml", path);
    test::equal(*sys::read_link(path, buffer), "../cxx.toml");
    test::check(sys::link_metadata(path)->kind == sys::FileKind::link);
    test::check(sys::metadata(path)->kind == sys::FileKind::file);
    test::check(sys::read_link("cxx.toml", buffer).error() == ErrorKind::invalid_input);
    *sys::remove_file(path);
    *sys::make_link("sys-test.tmp", path);  // itself
    test::check(sys::metadata(path).error() == ErrorKind::too_many_links);
    *sys::remove_file(path);

    auto file = *sys::open(path, OpenMode::create_new);
    *sys::lock(file);
    test::check(*sys::try_lock(file));  // it has the lock already
    *sys::write(file, bytes_of("x"));
    *sys::sync(file);
    *sys::close(file);
    test::check(!sys::metadata(path)->is_executable);
    *sys::set_executable(path, true);
    test::check(sys::metadata(path)->is_executable);
    *sys::set_executable(path, false);
    test::check(!sys::metadata(path)->is_executable);
    *sys::remove_file(path);

    Str directory = *sys::current_directory(buffer);
    test::equal(directory[0], '/');
    test::equal(directory.slice_from(directory.size() - 4), "/sys");
}};
