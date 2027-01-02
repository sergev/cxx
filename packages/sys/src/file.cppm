// Files and directories.
export module sys:file;

import core;
import :error;

export namespace sys {

using core::Span;
using core::Str;
using core::i64;
using core::u64;
using core::u8;
using core::usize;

// An open file. This is only a number: it has no destructor, and copies mean the same file.
struct Handle {
    core::i32 number;
    friend constexpr bool operator==(Handle, Handle) = default;
};

inline constexpr Handle standard_input{0};
inline constexpr Handle standard_output{1};
inline constexpr Handle standard_error{2};

enum class OpenMode : u8 {
    read,        // the file must exist
    write,       // creates the file, or removes its old contents
    append,      // creates the file if necessary, and always writes at the end
    create_new,  // the file must not exist
    update,      // for reading and writing; the file must exist
};

// Paths are UTF-8, at most 4095 bytes long, and contain no zero byte. Programs started by
// this one do not inherit the file.
Result<Handle> open(Str path, OpenMode mode);
Result<void> close(Handle file);

// Reads at most buffer.size() bytes. Returns how many; 0 means the end of the file. May
// return less than the file has.
Result<usize> read(Handle file, Span<u8> buffer);
// Writes at least one byte, if there are any, and returns how many.
Result<usize> write(Handle file, Span<const u8> data);

enum class SeekFrom : u8 { start, current, end };
// Moves the place for reading and writing. Returns the new distance from the start.
Result<u64> seek(Handle file, i64 offset, SeekFrom from);

// Whether the file is a terminal with a person in front of it.
bool is_terminal(Handle file);

// In characters.
struct TerminalSize {
    core::i32 columns, rows;
    friend constexpr bool operator==(TerminalSize, TerminalSize) = default;
};
// Nothing if the file is not a terminal, or its size is not known.
core::Option<TerminalSize> terminal_size(Handle file);

enum class FileKind : u8 { file, directory, link, other };

struct Metadata {
    FileKind kind;
    bool is_executable;  // by its owner
    u64 size;         // in bytes
    i64 modified;     // nanoseconds since 1970
};

Result<Metadata> metadata(Handle file);
// Follows symbolic links, so `kind` is never `link`.
Result<Metadata> metadata(Str path);
// Describes the link itself.
Result<Metadata> link_metadata(Str path);

// Allows or forbids to run the file as a program.
Result<void> set_executable(Str path, bool executable);

// Waits until no other program has locked the file, and locks it until it is closed. Only
// programs that also call this are kept away.
Result<void> lock(Handle file);
// The same, but does not wait. Returns whether the file is locked now.
Result<bool> try_lock(Handle file);
// Cuts the file to this size, or adds zeros. The place for reading and writing stays.
Result<void> set_size(Handle file, u64 size);
// Waits until the contents of the file are on the disk, so that they survive a power failure.
Result<void> sync(Handle file);

Result<void> remove_file(Str path);
Result<void> make_directory(Str path);
// The directory must be empty.
Result<void> remove_directory(Str path);
// Replaces `to` if it exists. Both must be on the same file system.
Result<void> rename(Str from, Str to);

// Creates a symbolic link. Nobody checks whether there is anything at `target`.
Result<void> make_link(Str target, Str path);
// Writes the target of a link into the buffer. 4096 bytes are always enough.
Result<Str> read_link(Str path, Span<char> buffer);

// The directory where relative paths start. 4096 bytes are always enough.
Result<Str> current_directory(Span<char> buffer);

// A directory that is open for reading. Like a Handle, it has no destructor.
struct Directory {
    void* state;
};

struct DirectoryEntry {
    Str name;  // valid until the next call
    FileKind kind;
};

Result<Directory> open_directory(Str path);
// Returns the next entry, or nothing after the last one. Leaves out "." and "..". The order is
// not defined.
Result<core::Option<DirectoryEntry>> read_directory(Directory directory);
void close_directory(Directory directory);

}  // namespace sys
