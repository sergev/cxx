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

core::Option<TerminalSize> terminal_size(Handle file) {
    constexpr unsigned long get_size = 0x4008'7468;
    u16 size[4] = {};
    if (ioctl(file.number, get_size, size) == -1 || size[0] == 0 || size[1] == 0)
        return core::none;
    return TerminalSize{size[1], size[0]};
}

static FileKind kind_of(u32 mode) {
    switch (mode & 0170000) {
    case 0100000: return FileKind::file;
    case 0040000: return FileKind::directory;
    case 0120000: return FileKind::link;
    default: return FileKind::other;
    }
}

static Metadata convert(const Stat& stat) {
    return {kind_of(stat.mode), (stat.mode & 0100) != 0, u64(stat.size),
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

Result<void> set_executable(Str path, bool executable) {
    CPath c_path(path);
    if (!c_path.is_valid())
        return Error(ErrorKind::invalid_input);
    Stat stat;
    if (auto r = call([&] { return ::stat(c_path.data(), &stat); }); !r)
        return r.error();
    // Whoever may read the file may also run it.
    int mode = stat.mode & 07777;
    mode = executable ? mode | (mode & 0444) >> 2 : mode & ~0111;
    return without_value(call([&] { return chmod(c_path.data(), static_cast<u16>(mode)); }));
}

Result<void> lock(Handle file) {
    constexpr int exclusive = 2;
    return without_value(call([&] { return flock(file.number, exclusive); }));
}

Result<bool> try_lock(Handle file) {
    constexpr int exclusive = 2, without_waiting = 4;
    auto locked = call([&] { return flock(file.number, exclusive | without_waiting); });
    if (locked)
        return true;
    if (locked.error() == ErrorKind::would_block)
        return false;
    return locked.error();
}

Result<void> set_size(Handle file, u64 size) {
    if (size > u64(core::max_of<i64>))
        return Error(ErrorKind::invalid_input);
    return without_value(call([&] { return ftruncate(file.number, static_cast<i64>(size)); }));
}

Result<void> sync(Handle file) {
    return without_value(call([&] { return fsync(file.number); }));
}

Result<void> make_link(Str target, Str path) {
    CPath c_target(target), c_path(path);
    if (!c_target.is_valid() || !c_path.is_valid())
        return Error(ErrorKind::invalid_input);
    return without_value(call([&] { return symlink(c_target.data(), c_path.data()); }));
}

Result<Str> read_link(Str path, Span<char> buffer) {
    CPath c_path(path);
    if (!c_path.is_valid())
        return Error(ErrorKind::invalid_input);
    return call([&] { return readlink(c_path.data(), buffer.data(), buffer.size()); })
        .map([&](isize size) { return Str(buffer.data(), usize(size)); });
}

Result<Str> current_directory(Span<char> buffer) {
    if (!getcwd(buffer.data(), buffer.size()))
        return error_from(*__error());
    return Str::from_c(buffer.data());
}

static bool is_dots(const char* name) {
    return name[0] == '.' && (name[1] == '\0' || (name[1] == '.' && name[2] == '\0'));
}

Result<Directory> open_directory(Str path) {
    CPath c_path(path);
    if (!c_path.is_valid())
        return Error(ErrorKind::invalid_input);
    void* directory = opendir(c_path.data());
    if (!directory)
        return error_from(*__error());
    return Directory{directory};
}

Result<core::Option<DirectoryEntry>> read_directory(Directory directory) {
    for (;;) {
        *__error() = 0;  // the only way to tell the end from a failure
        const Dirent* entry = readdir(directory.state);
        if (!entry) {
            if (i32 code = *__error())
                return error_from(code);
            return core::none;
        }
        if (is_dots(entry->name))
            continue;
        FileKind kind = kind_of(u32(entry->type) << 12);
        if (entry->type == 0) {  // this file system does not tell
            constexpr int no_follow = 0x20;
            Stat stat;
            if (fstatat(dirfd(directory.state), entry->name, &stat, no_follow) == 0)
                kind = kind_of(stat.mode);
        }
        return DirectoryEntry{Str(entry->name, entry->name_size), kind};
    }
}

void close_directory(Directory directory) {
    (void)closedir(directory.state);
}

}  // namespace sys
