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

core::Option<TerminalSize> terminal_size(Handle file) {
    constexpr int get_size = 0x5413;
    u16 size[4] = {};
    if (!call(Call::ioctl, file.number, get_size, size) || size[0] == 0 || size[1] == 0)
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

static Result<Metadata> read_metadata(int directory, const char* path, int flags) {
    constexpr int basic_fields = 0x7ff;
    Stat stat{};
    if (auto r = call(Call::statx, directory, path, flags, basic_fields, &stat); !r)
        return r.error();
    return Metadata{kind_of(stat.mode), (stat.mode & 0100) != 0, stat.size,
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

static constexpr int no_follow = 0x100;

Result<Metadata> link_metadata(Str path) {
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

Result<void> set_executable(Str path, bool executable) {
    CPath c_path(path);
    if (!c_path.is_valid())
        return Error(ErrorKind::invalid_input);
    Stat stat{};
    constexpr int mode_field = 2;
    if (auto r = call(Call::statx, here, c_path.data(), 0, mode_field, &stat); !r)
        return r.error();
    // Whoever may read the file may also run it.
    int mode = stat.mode & 07777;
    mode = executable ? mode | (mode & 0444) >> 2 : mode & ~0111;
    return without_value(call(Call::fchmodat, here, c_path.data(), mode));
}

Result<void> lock(Handle file) {
    constexpr int exclusive = 2;
    return without_value(call(Call::flock, file.number, exclusive));
}

Result<bool> try_lock(Handle file) {
    constexpr int exclusive = 2, without_waiting = 4;
    auto locked = call(Call::flock, file.number, exclusive | without_waiting);
    if (locked)
        return true;
    if (locked.error() == ErrorKind::would_block)
        return false;
    return locked.error();
}

Result<void> set_size(Handle file, u64 size) {
    if (size > u64(core::max_of<i64>))
        return Error(ErrorKind::invalid_input);
    return without_value(call(Call::ftruncate, file.number, static_cast<long>(size)));
}

Result<void> sync(Handle file) {
    return without_value(call(Call::fsync, file.number));
}

Result<void> make_link(Str target, Str path) {
    CPath c_target(target), c_path(path);
    if (!c_target.is_valid() || !c_path.is_valid())
        return Error(ErrorKind::invalid_input);
    return without_value(call(Call::symlinkat, c_target.data(), here, c_path.data()));
}

Result<Str> read_link(Str path, Span<char> buffer) {
    CPath c_path(path);
    if (!c_path.is_valid())
        return Error(ErrorKind::invalid_input);
    return call(Call::readlinkat, here, c_path.data(), buffer.data(), static_cast<long>(buffer.size()))
        .map([&](long size) { return Str(buffer.data(), usize(size)); });
}

Result<Str> current_directory(Span<char> buffer) {
    // The size includes a zero byte.
    return call(Call::getcwd, buffer.data(), static_cast<long>(buffer.size())).map([&](long size) {
        return Str(buffer.data(), usize(size) - 1);
    });
}

// The system gives several entries at a time.
struct DirectoryState {
    static constexpr usize size = 65536;

    i32 file;
    u32 next, end;  // positions in the buffer
    alignas(8) char buffer[];
};

struct RawEntry {
    u64 inode;
    i64 position;
    u16 entry_size;
    u8 type;
    char name[];
};

static bool is_dots(const char* name) {
    return name[0] == '.' && (name[1] == '\0' || (name[1] == '.' && name[2] == '\0'));
}

Result<Directory> open_directory(Str path) {
#if defined(__aarch64__)
    constexpr int directory = 0x4000;
#elif defined(__x86_64__)
    constexpr int directory = 0x10000;
#endif
    constexpr int close_on_exec = 0x80000;
    CPath c_path(path);
    if (!c_path.is_valid())
        return Error(ErrorKind::invalid_input);
    auto file = call(Call::openat, here, c_path.data(), directory | close_on_exec);
    if (!file)
        return file.error();
    auto memory = map_memory(DirectoryState::size);
    if (!memory) {
        (void)close(Handle{static_cast<i32>(*file)});
        return memory.error();
    }
    auto* state = ::new (*memory) DirectoryState;
    state->file = static_cast<i32>(*file);
    state->next = state->end = 0;
    return Directory{state};
}

Result<core::Option<DirectoryEntry>> read_directory(Directory directory) {
    auto& state = *static_cast<DirectoryState*>(directory.state);
    for (;;) {
        if (state.next == state.end) {
            constexpr long space = DirectoryState::size - sizeof(DirectoryState);
            auto count = call(Call::getdents64, state.file, state.buffer, space);
            if (!count)
                return count.error();
            if (*count == 0)
                return core::none;
            state.next = 0;
            state.end = static_cast<u32>(*count);
        }
        auto* entry = reinterpret_cast<const RawEntry*>(state.buffer + state.next);
        state.next += entry->entry_size;
        if (is_dots(entry->name))
            continue;
        FileKind kind = kind_of(u32(entry->type) << 12);
        if (entry->type == 0) {  // this file system does not tell
            auto data = read_metadata(state.file, entry->name, no_follow);
            if (data)
                kind = data->kind;
        }
        return DirectoryEntry{Str::from_c(entry->name), kind};
    }
}

void close_directory(Directory directory) {
    auto* state = static_cast<DirectoryState*>(directory.state);
    (void)close(Handle{state->file});
    unmap_memory(state, DirectoryState::size);
}

}  // namespace sys
