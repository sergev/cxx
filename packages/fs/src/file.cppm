// Files.
export module fs:file;

import core;
import sys;
import collections;
import text;
import time;
import io;
import :path;

export namespace fs {

using collections::Vec;
using core::i64, core::Span, core::u64, core::u8;
using io::Result;
using sys::FileKind, sys::SeekFrom;

// What the system knows about a file.
struct Metadata {
    FileKind kind;
    bool is_executable;  // by its owner
    u64 size;            // in bytes
    time::Timestamp modified;
};

// An open file, which is closed by the destructor.
//
// Each call goes to the system. Use `io::BufferedReader` or `io::BufferedWriter` for many small
// pieces. Programs started by this one do not get the file.
class [[nodiscard]] File : public io::Reader, public io::Writer {
public:
    // Opens an existing file for reading.
    static Result<File> open(Str path);
    // Opens a file for writing. Creates it, or removes its old contents.
    static Result<File> create(Str path);
    // The same, but fails if the file exists.
    static Result<File> create_new(Str path);
    // Opens a file for writing at its end. Creates it if necessary.
    static Result<File> open_append(Str path);
    // Opens an existing file for reading and writing.
    static Result<File> open_update(Str path);

    File(File&& other) : handle_(core::exchange(other.handle_, no_file)) {}
    File& operator=(File&& other);
    ~File();

    // After `close` or a move, these panic.
    Result<usize> read(Span<u8> buffer) override;
    Result<usize> write(Span<const u8> data) override;
    // Moves the place for reading and writing. Returns the new distance from the start.
    Result<u64> seek(i64 offset, SeekFrom from = SeekFrom::start);
    Result<Metadata> metadata() const;
    // Waits until no other program has locked the file, and locks it until it is closed. Only
    // programs that also call this are kept away.
    Result<void> lock();
    // The same, but does not wait. Returns whether the file is locked now.
    Result<bool> try_lock();
    // Cuts the file to this size, or adds zeros at its end. The place for reading and writing stays.
    Result<void> set_size(u64 size);
    // Waits until the contents are on the disk, so that they survive a power failure.
    Result<void> sync();
    // Closes the file now. Some file systems report here that writing has failed, which the
    // destructor must ignore.
    Result<void> close();

    // For functions of the packages `sys` and `process`. It stays the property of this File.
    sys::Handle handle() const { return checked(); }

private:
    static constexpr sys::Handle no_file{-1};
    explicit File(sys::Handle handle) : handle_(handle) {}
    static Result<File> open_as(Str path, sys::OpenMode mode);
    sys::Handle checked() const;

    sys::Handle handle_;
};

// Whole files

// Fails with "invalid text" if the file is not UTF-8.
Result<String> read_text(Str path);
Result<Vec<u8>> read_bytes(Str path);
// Create the file, or replace its old contents.
Result<void> write_text(Str path, Str text);
Result<void> write_bytes(Str path, Span<const u8> data);
// The same in one step: others see the old contents or the new ones, but never a part. Needs
// permission to create files in the directory. If `path` is a symbolic link, replaces the link.
Result<void> replace_text(Str path, Str text);
Result<void> replace_bytes(Str path, Span<const u8> data);

// Copies the contents, and whether the file is a program. Replaces `to` if it exists.
Result<void> copy_file(Str from, Str to);
// Gives a file or directory another name on the same disk. Replaces `to` if it is a file.
Result<void> rename(Str from, Str to);
Result<void> remove_file(Str path);

// Asking about files. These follow symbolic links, except for `link_metadata`.

Result<Metadata> metadata(Str path);
Result<Metadata> link_metadata(Str path);
// False also if the answer cannot be found out, because a directory above cannot be read.
bool exists(Str path);
bool is_file(Str path);
bool is_directory(Str path);

// Allows or forbids to run the file as a program.
Result<void> set_executable(Str path, bool executable);

// Creates a symbolic link. Nobody checks whether there is anything at `target`, which is
// relative to the directory of the link.
Result<void> make_link(Str target, Str path);
Result<String> read_link(Str path);

// Makes a path absolute. It need not exist.
Result<String> absolute_path(Str path);
// The absolute path without symbolic links, "." and "..". It must exist.
Result<String> real_path(Str path);

}  // namespace fs
