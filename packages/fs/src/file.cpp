module fs;

import core;
import sys;
import collections;
import env;
import text;
import time;
import io;

namespace fs {

// Errors of the system are also errors of `io`.
template <class T>
static Result<T> convert(sys::Result<T>&& result) {
    if (!result)
        return io::Error(result.error());
    if constexpr (core::Void<T>)
        return {};
    else
        return *core::move(result);
}

static Result<Metadata> convert_metadata(const sys::Result<sys::Metadata>& result) {
    if (!result)
        return io::Error(result.error());
    return Metadata{result->kind, result->is_executable, result->size,
                    time::Timestamp::from_unix_nanoseconds(result->modified)};
}

// File

Result<File> File::open_as(Str path, sys::OpenMode mode) {
    auto handle = sys::open(path, mode);
    if (!handle)
        return io::Error(handle.error());
    return File(*handle);
}

Result<File> File::open(Str path) { return open_as(path, sys::OpenMode::read); }
Result<File> File::create(Str path) { return open_as(path, sys::OpenMode::write); }
Result<File> File::create_new(Str path) { return open_as(path, sys::OpenMode::create_new); }
Result<File> File::open_append(Str path) { return open_as(path, sys::OpenMode::append); }
Result<File> File::open_update(Str path) { return open_as(path, sys::OpenMode::update); }

File& File::operator=(File&& other) {
    File old = core::move(other);
    core::swap(handle_, old.handle_);
    return *this;
}

File::~File() {
    if (handle_ != no_file)
        (void)sys::close(handle_);
}

sys::Handle File::checked() const {
    core::check(handle_ != no_file, "the File is closed");
    return handle_;
}

Result<usize> File::read(Span<u8> buffer) { return convert(sys::read(checked(), buffer)); }
Result<usize> File::write(Span<const u8> data) { return convert(sys::write(checked(), data)); }
Result<u64> File::seek(i64 offset, SeekFrom from) {
    return convert(sys::seek(checked(), offset, from));
}
Result<Metadata> File::metadata() const { return convert_metadata(sys::metadata(checked())); }
Result<void> File::lock() { return convert(sys::lock(checked())); }
Result<bool> File::try_lock() { return convert(sys::try_lock(checked())); }
Result<void> File::set_size(u64 size) { return convert(sys::set_size(checked(), size)); }
Result<void> File::sync() { return convert(sys::sync(checked())); }
Result<void> File::close() {
    sys::Handle handle = checked();
    handle_ = no_file;
    return convert(sys::close(handle));
}

// Whole files

Result<String> read_text(Str path) {
    auto file = File::open(path);
    if (!file)
        return file.error();
    return file->read_text();
}

Result<Vec<u8>> read_bytes(Str path) {
    auto file = File::open(path);
    if (!file)
        return file.error();
    auto data = file->metadata();
    if (!data)
        return data.error();
    // One byte more, to notice the end without asking for more memory. The size is only a hint:
    // it may change, and it is 0 for files such as those in /proc.
    auto result = Vec<u8>::filled(usize(data->size) + 1, 0);
    usize size = 0;
    for (;;) {
        auto count = file->read(result.slice(size, result.size()));
        if (!count)
            return count.error();
        if (*count == 0)
            break;
        size += *count;
        if (size == result.size())
            result.resize(core::max(2 * size, 8192), 0);
    }
    result.truncate(size);
    return result;
}

static Result<void> write_and_close(File& file, Span<const u8> data) {
    if (auto r = file.write_all(data); !r)
        return r.error();
    return file.close();
}

Result<void> write_bytes(Str path, Span<const u8> data) {
    auto file = File::create(path);
    if (!file)
        return file.error();
    return write_and_close(*file, data);
}

Result<void> write_text(Str path, Str text) {
    return write_bytes(path, core::bytes_of(text));
}

Result<void> replace_bytes(Str path, Span<const u8> data) {
    // In the same directory, because renaming works only on one disk.
    auto file = TemporaryFile::create_in(parent(path).value_or("/"));
    if (!file)
        return file.error();
    if (auto r = write_and_close(file->file(), data); !r)
        return r.error();
    return file->keep_as(path);
}

Result<void> replace_text(Str path, Str text) {
    return replace_bytes(path, core::bytes_of(text));
}

Result<void> copy_file(Str from, Str to) {
    auto source = File::open(from);
    if (!source)
        return source.error();
    auto data = source->metadata();
    if (!data)
        return data.error();
    auto target = File::create(to);
    if (!target)
        return target.error();
    auto buffer = Vec<u8>::filled(65536, 0);
    for (;;) {
        auto count = source->read(buffer);
        if (!count)
            return count.error();
        if (*count == 0)
            break;
        if (auto r = target->write_all(buffer.slice(0, *count)); !r)
            return r.error();
    }
    if (auto r = target->close(); !r)
        return r.error();
    return set_executable(to, data->is_executable);
}

Result<void> rename(Str from, Str to) { return convert(sys::rename(from, to)); }
Result<void> remove_file(Str path) { return convert(sys::remove_file(path)); }

Result<Metadata> metadata(Str path) { return convert_metadata(sys::metadata(path)); }
Result<Metadata> link_metadata(Str path) { return convert_metadata(sys::link_metadata(path)); }

bool exists(Str path) { return bool(sys::metadata(path)); }
bool is_file(Str path) {
    auto data = sys::metadata(path);
    return data && data->kind == FileKind::file;
}
bool is_directory(Str path) {
    auto data = sys::metadata(path);
    return data && data->kind == FileKind::directory;
}

Result<void> set_executable(Str path, bool executable) {
    return convert(sys::set_executable(path, executable));
}

Result<void> make_link(Str target, Str path) { return convert(sys::make_link(target, path)); }

Result<String> read_link(Str path) {
    char buffer[4096];
    auto target = sys::read_link(path, buffer);
    if (!target)
        return io::Error(target.error());
    return String(*target);
}

Result<String> absolute_path(Str path) {
    if (is_absolute(path))
        return String(path);
    auto directory = env::current_directory();
    if (!directory)
        return io::Error(directory.error());
    return join(*directory, path);
}

Result<String> real_path(Str path) {
    // Also reports an empty path, a missing file, and links that go in a circle.
    if (auto data = metadata(path); !data)
        return data.error();
    auto absolute = absolute_path(path);
    if (!absolute)
        return absolute.error();
    String rest = core::move(*absolute), result("/");
    while (!rest.is_empty()) {
        auto halves = text::split_once(rest, "/").value_or({rest, ""});
        String part(halves.before);
        rest = String(halves.after);
        if (part.is_empty() || part == ".")
            continue;
        if (part == "..") {
            result = String(parent(result).value_or("/"));
            continue;
        }
        String next = join(result, part);
        auto data = link_metadata(next);
        if (!data)
            return data.error();
        if (data->kind != FileKind::link) {
            result = core::move(next);
            continue;
        }
        auto target = read_link(next);
        if (!target)
            return target.error();
        if (is_absolute(*target))
            result = String("/");
        rest = text::concat(*target, "/", rest);
    }
    return result;
}

}  // namespace fs
