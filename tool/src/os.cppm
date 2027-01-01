// What the tool asks of the operating system. Adds to the packages `fs` and `process` what the
// user should read when something fails.
export module cxx:os;

import core;
import fs;
import sys;
import :error;

export namespace cxx::os {

inline constexpr bool is_macos = sys::system == sys::System::macos;
inline constexpr bool is_arm64 = sys::processor == sys::Processor::arm64;

// Files. Where there is no Result, the functions of `fs` are good enough.

bool is_executable(Str path);
// Must be UTF-8.
Result<String> read_text(Str path);
Result<Vec<u8>> read_bytes(Str path);
// Replace the file in one step, so that a reader never sees a partial one.
Result<void> write_file(Str path, Str text);
Result<void> write_file(Str path, Span<const u8> data);
// Succeeds if there is no such file.
Result<void> remove_file(Str path);
// All files below a directory, sorted, relative to it. Hidden ones are left out.
Result<Vec<String>> list_files(Str directory);
// Everything in one directory, sorted, including hidden names.
Result<Vec<fs::Entry>> list_directory(Str directory);
// Removes a directory with everything in it. Does not follow symbolic links. Succeeds if there
// is no such directory.
Result<void> remove_tree(Str directory);
// Gives a file or directory another name on the same disk.
Result<void> rename(Str from, Str to);
// Creates missing parents too. Succeeds if the directory exists.
Result<void> make_directories(Str path);
// Fails if anything with that name exists.
Result<void> make_new_directory(Str path);
// Absolute, without symbolic links, "." or "..".
Result<String> real_path(Str path);
// Waits until no other process has the lock, and keeps it until the result is destroyed.
Result<fs::File> lock_file(Str path);

// Programs. The status of one that was killed by a signal is 128 plus the number of the signal,
// as in a shell.

struct Output {
    i32 status;
    String out, err;
};
// Runs a program in a directory; "" means the current one. Its input is empty.
Result<Output> capture(Str program, const Vec<String>& arguments, Str directory = "");
// Runs the same program several times, with different arguments and up to `at_once` at the same
// time. Each one may write only a few lines.
Result<Vec<Output>> capture_all(Str program, const Vec<Vec<String>>& arguments, usize at_once);
enum class Stdout : u8 { inherit, to_stderr };
Result<i32> run(Str program, const Vec<String>& arguments, Str directory = "",
                Stdout out = Stdout::inherit);
// Replaces this process. Returns only on failure.
Error replace(Str program, const Vec<String>& arguments);

// Does nothing for a while.
inline void wait_seconds(i32 seconds) { sys::sleep(i64(seconds) * 1000000000); }

}  // namespace cxx::os
