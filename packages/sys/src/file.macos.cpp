module sys;

import core;
import :path;
import :system;

namespace sys {

// The system rejects larger requests.
static constexpr usize max_transfer = usize(1) << 30;

static Result<void> without_value(const Result<int>& result) {
    if (!result)
        return result.error();
    return {};
}

Result<Handle> open(Str path, OpenMode mode) {
    enum { write_only = 1, read_write = 2, at_end = 8, create = 0x200, truncate = 0x400,
           exclusive = 0x800, close_on_exec = 0x1000000 };
    CPath c_path(path);
    if (!c_path.is_valid())
        return Error(ErrorKind::invalid_input);
    int flags = close_on_exec;
    switch (mode) {
    case OpenMode::read: break;
    case OpenMode::write: flags |= write_only | create | truncate; break;
    case OpenMode::append: flags |= write_only | create | at_end; break;
    case OpenMode::create_new: flags |= write_only | create | exclusive; break;
    case OpenMode::update: flags |= read_write; break;
    }
    return call([&] { return ::open(c_path.data(), flags, 0666); })
        .map([](int number) { return Handle{number}; });
}

Result<void> close(Handle file) {
    // After an interruption the file is closed all the same, so do not try again.
    if (::close(file.number) == -1 && *__error() != 4)
        return error_from(*__error());
    return {};
}

Result<usize> read(Handle file, Span<u8> buffer) {
    usize size = core::min(buffer.size(), max_transfer);
    return call([&] { return ::read(file.number, buffer.data(), size); })
        .map([](isize n) { return usize(n); });
}

Result<usize> write(Handle file, Span<const u8> data) {
    usize size = core::min(data.size(), max_transfer);
    return call([&] { return ::write(file.number, data.data(), size); })
        .map([](isize n) { return usize(n); });
}

Result<u64> seek(Handle file, i64 offset, SeekFrom from) {
    return call([&] { return lseek(file.number, offset, static_cast<int>(from)); })
        .map([](i64 n) { return u64(n); });
}

bool is_terminal(Handle file) {
    return isatty(file.number) == 1;
}

static Metadata convert(const Stat& stat) {
    FileKind kind = FileKind::other;
    switch (stat.mode & 0170000) {
    case 0100000: kind = FileKind::file; break;
    case 0040000: kind = FileKind::directory; break;
    case 0120000: kind = FileKind::link; break;
    }
    return {kind, (stat.mode & 0100) != 0, u64(stat.size),
            stat.modified.seconds * 1'000'000'000 + stat.modified.nanoseconds};
}

Result<Metadata> metadata(Handle file) {
    Stat stat;
    return call([&] { return fstat(file.number, &stat); }).map([&](int) { return convert(stat); });
}

Result<Metadata> metadata(Str path) {
    CPath c_path(path);
    if (!c_path.is_valid())
        return Error(ErrorKind::invalid_input);
    Stat stat;
    return call([&] { return ::stat(c_path.data(), &stat); }).map([&](int) { return convert(stat); });
}

Result<Metadata> link_metadata(Str path) {
    CPath c_path(path);
    if (!c_path.is_valid())
        return Error(ErrorKind::invalid_input);
    Stat stat;
    return call([&] { return lstat(c_path.data(), &stat); }).map([&](int) { return convert(stat); });
}

Result<void> remove_file(Str path) {
    CPath c_path(path);
    if (!c_path.is_valid())
        return Error(ErrorKind::invalid_input);
    return without_value(call([&] { return unlink(c_path.data()); }));
}

Result<void> make_directory(Str path) {
    CPath c_path(path);
    if (!c_path.is_valid())
        return Error(ErrorKind::invalid_input);
    return without_value(call([&] { return mkdir(c_path.data(), 0777); }));
}

Result<void> remove_directory(Str path) {
    CPath c_path(path);
    if (!c_path.is_valid())
        return Error(ErrorKind::invalid_input);
    return without_value(call([&] { return rmdir(c_path.data()); }));
}

Result<void> rename(Str from, Str to) {
    CPath c_from(from), c_to(to);
    if (!c_from.is_valid() || !c_to.is_valid())
        return Error(ErrorKind::invalid_input);
    return without_value(call([&] { return ::rename(c_from.data(), c_to.data()); }));
}

}  // namespace sys
