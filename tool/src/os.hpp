// Everything the tool asks of the operating system. No other file may include system
// headers, so that only this layer changes when the tool moves to the new library.
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "result.hpp"

namespace os {

#ifdef __APPLE__
inline constexpr bool is_macos = true;
#else
inline constexpr bool is_macos = false;
#endif
#ifdef __aarch64__
inline constexpr bool is_arm64 = true;
#else
inline constexpr bool is_arm64 = false;
#endif

// Files
bool exists(const std::string& path);
bool is_directory(const std::string& path);
bool is_executable(const std::string& path);
Result<std::string> read_file(const std::string& path);
// Replaces the file in one step, so that a reader never sees a partial one.
Result<void> write_file(const std::string& path, std::string_view data);
Result<void> remove_file(const std::string& path);
// All files below a directory, sorted, relative to it. Hidden ones are left out.
Result<std::vector<std::string>> list_files(const std::string& dir);
enum class EntryKind { file, directory, link, other };
struct Entry {
    std::string name;
    EntryKind kind;
};
// Everything in one directory, sorted, including hidden names.
Result<std::vector<Entry>> list_directory(const std::string& dir);
// Removes a directory with everything in it. Does not follow symbolic links. Succeeds if there
// is no such directory.
Result<void> remove_tree(const std::string& dir);
// Gives a file or directory another name on the same disk.
Result<void> rename_path(const std::string& from, const std::string& to);
// Creates missing parents too. Succeeds if the directory exists.
Result<void> make_directories(const std::string& path);
// Fails if anything with that name exists.
Result<void> make_new_directory(const std::string& path);
// Absolute, without symbolic links, "." or "..".
Result<std::string> real_path(const std::string& path);

// Keeps other processes that use the same file waiting, until it is destroyed.
class FileLock {
public:
    static Result<FileLock> acquire(const std::string& path);
    FileLock(FileLock&& other) : file_(other.file_) { other.file_ = -1; }
    FileLock& operator=(FileLock&&) = delete;
    ~FileLock();

private:
    explicit FileLock(int file) : file_(file) {}
    int file_;
};

// Environment
std::string current_directory();
std::optional<std::string> variable(const char* name);
// Looks for a program in PATH.
std::optional<std::string> find_program(const std::string& name);

// Processes. The first element of `command` is the path of the program. The exit status
// of a program killed by a signal is 128 plus the signal number, as in a shell.
struct Output {
    int status;
    std::string out;
    std::string err;
};
Result<Output> capture(const std::vector<std::string>& command, const std::string& dir = ".");
enum class Stdout { inherit, to_stderr };
Result<int> run(const std::vector<std::string>& command, const std::string& dir = ".",
                Stdout out = Stdout::inherit);
// Replaces this process. Returns only on failure.
Error execute(const std::vector<std::string>& command);

// Terminal
void print(std::string_view text);
void print_error(std::string_view text);

}  // namespace os
