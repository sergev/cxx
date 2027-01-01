module sys;

import core;
import :path;
import :system;

namespace sys {

static Result<void> without_value(const Result<long>& result) {
    if (!result)
        return result.error();
    return {};
}

Result<Handle> open(Str path, OpenMode mode) {
    enum { write_only = 1, read_write = 2, create = 0x40, exclusive = 0x80, truncate = 0x200,
           at_end = 0x400, close_on_exec = 0x80000 };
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
    return call(Call::openat, here, c_path.data(), flags, 0666).map([](long number) {
        return Handle{static_cast<i32>(number)};
    });
}

Result<void> close(Handle file) {
    // After an interruption the file is closed all the same, so do not try again.
    long result = raw_call(Call::close, file.number, 0, 0, 0, 0, 0);
    if (result < 0 && result != -4)
        return error_from(static_cast<i32>(-result));
    return {};
}

Result<usize> read(Handle file, Span<u8> buffer) {
    return call(Call::read, file.number, buffer.data(), static_cast<long>(buffer.size()))
        .map([](long n) { return usize(n); });
}

Result<usize> write(Handle file, Span<const u8> data) {
    return call(Call::write, file.number, data.data(), static_cast<long>(data.size()))
        .map([](long n) { return usize(n); });
}

Result<u64> seek(Handle file, i64 offset, SeekFrom from) {
    return call(Call::lseek, file.number, static_cast<long>(offset), static_cast<long>(from))
        .map([](long n) { return u64(n); });
}

bool is_terminal(Handle file) {
    // Only a terminal has terminal settings.
    constexpr int get_settings = 0x5401;
    alignas(8) char settings[64];
    return bool(call(Call::ioctl, file.number, get_settings, settings));
}

static Result<Metadata> read_metadata(int directory, const char* path, int flags) {
    constexpr int basic_fields = 0x7ff;
    Stat stat{};
    if (auto r = call(Call::statx, directory, path, flags, basic_fields, &stat); !r)
        return r.error();
    FileKind kind = FileKind::other;
    switch (stat.mode & 0170000) {
    case 0100000: kind = FileKind::file; break;
    case 0040000: kind = FileKind::directory; break;
    case 0120000: kind = FileKind::link; break;
    }
    return Metadata{kind, (stat.mode & 0100) != 0, stat.size,
                    stat.modified.seconds * 1'000'000'000 + stat.modified.nanoseconds};
}

Result<Metadata> metadata(Handle file) {
    constexpr int empty_path = 0x1000;
    return read_metadata(file.number, "", empty_path);
}

Result<Metadata> metadata(Str path) {
    CPath c_path(path);
    if (!c_path.is_valid())
        return Error(ErrorKind::invalid_input);
    return read_metadata(here, c_path.data(), 0);
}

Result<Metadata> link_metadata(Str path) {
    constexpr int no_follow = 0x100;
    CPath c_path(path);
    if (!c_path.is_valid())
        return Error(ErrorKind::invalid_input);
    return read_metadata(here, c_path.data(), no_follow);
}

Result<void> remove_file(Str path) {
    CPath c_path(path);
    if (!c_path.is_valid())
        return Error(ErrorKind::invalid_input);
    return without_value(call(Call::unlinkat, here, c_path.data(), 0));
}

Result<void> make_directory(Str path) {
    CPath c_path(path);
    if (!c_path.is_valid())
        return Error(ErrorKind::invalid_input);
    return without_value(call(Call::mkdirat, here, c_path.data(), 0777));
}

Result<void> remove_directory(Str path) {
    constexpr int directory = 0x200;
    CPath c_path(path);
    if (!c_path.is_valid())
        return Error(ErrorKind::invalid_input);
    return without_value(call(Call::unlinkat, here, c_path.data(), directory));
}

Result<void> rename(Str from, Str to) {
    CPath c_from(from), c_to(to);
    if (!c_from.is_valid() || !c_to.is_valid())
        return Error(ErrorKind::invalid_input);
    return without_value(call(Call::renameat, here, c_from.data(), here, c_to.data()));
}

}  // namespace sys
