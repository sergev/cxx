#include "os.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "path.hpp"

namespace os {

static Error failure(const std::string& action, const std::string& path) {
    return {"cannot " + action + " '" + path + "': " + std::strerror(errno)};
}

bool exists(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

bool is_directory(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool is_executable(const std::string& path) {
    return access(path.c_str(), X_OK) == 0 && !is_directory(path);
}

Result<std::string> read_file(const std::string& path) {
    int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return failure("read", path);
    std::string data;
    char buffer[65536];
    for (;;) {
        ssize_t n = read(fd, buffer, sizeof buffer);
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0) {
            Error error = failure("read", path);
            close(fd);
            return error;
        }
        if (n == 0)
            break;
        data.append(buffer, n);
    }
    close(fd);
    return data;
}

static bool write_all(int fd, std::string_view data) {
    while (!data.empty()) {
        ssize_t n = write(fd, data.data(), data.size());
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0)
            return false;
        data.remove_prefix(n);
    }
    return true;
}

Result<void> write_file(const std::string& path, std::string_view data) {
    std::string temporary = path + ".tmp" + std::to_string(getpid());
    int fd = open(temporary.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
    if (fd < 0)
        return failure("write", path);
    bool ok = write_all(fd, data);
    ok = close(fd) == 0 && ok;
    if (!ok || rename(temporary.c_str(), path.c_str()) != 0) {
        Error error = failure("write", path);
        unlink(temporary.c_str());
        return error;
    }
    return {};
}

Result<void> remove_file(const std::string& path) {
    if (unlink(path.c_str()) != 0 && errno != ENOENT)
        return failure("remove", path);
    return {};
}

static Result<void> list_into(std::vector<std::string>& files, const std::string& dir,
                              const std::string& prefix) {
    DIR* handle = opendir(dir.c_str());
    if (!handle)
        return failure("read directory", dir);
    std::vector<std::string> names;
    while (dirent* entry = readdir(handle))
        if (entry->d_name[0] != '.')
            names.push_back(entry->d_name);
    closedir(handle);
    for (const auto& name : names) {
        std::string full = path::join(dir, name), shown = path::join(prefix, name);
        if (!is_directory(full)) {
            files.push_back(shown);
        } else if (auto r = list_into(files, full, shown); !r) {
            return r;
        }
    }
    return {};
}

Result<std::vector<std::string>> list_files(const std::string& dir) {
    std::vector<std::string> files;
    if (auto r = list_into(files, dir, ""); !r)
        return r.error();
    std::sort(files.begin(), files.end());
    return files;
}

Result<std::vector<Entry>> list_directory(const std::string& dir) {
    DIR* handle = opendir(dir.c_str());
    if (!handle)
        return failure("read directory", dir);
    std::vector<Entry> entries;
    while (dirent* item = readdir(handle)) {
        std::string name = item->d_name;
        if (name == "." || name == "..")
            continue;
        struct stat st;
        if (lstat(path::join(dir, name).c_str(), &st) != 0)
            continue;  // removed just now
        entries.push_back({name, S_ISREG(st.st_mode)   ? EntryKind::file
                                 : S_ISDIR(st.st_mode) ? EntryKind::directory
                                 : S_ISLNK(st.st_mode) ? EntryKind::link
                                                       : EntryKind::other});
    }
    closedir(handle);
    std::ranges::sort(entries, {}, &Entry::name);
    return entries;
}

Result<void> remove_tree(const std::string& dir) {
    if (!exists(dir))
        return {};
    auto entries = list_directory(dir);
    if (!entries)
        return entries.error();
    for (const auto& entry : *entries) {
        std::string path = path::join(dir, entry.name);
        auto r = entry.kind == EntryKind::directory ? remove_tree(path) : remove_file(path);
        if (!r)
            return r;
    }
    if (rmdir(dir.c_str()) != 0)
        return failure("remove", dir);
    return {};
}

Result<void> rename_path(const std::string& from, const std::string& to) {
    if (rename(from.c_str(), to.c_str()) != 0)
        return failure("create", to);
    return {};
}

Result<void> make_directories(const std::string& path) {
    if (mkdir(path.c_str(), 0777) == 0)
        return {};
    int reason = errno;
    if (is_directory(path))
        return {};
    std::string parent = path::parent(path);
    errno = reason;
    if (reason != ENOENT || parent == path)
        return failure("create directory", path);
    if (auto r = make_directories(parent); !r)
        return r;
    if (mkdir(path.c_str(), 0777) != 0 && errno != EEXIST)
        return failure("create directory", path);
    return {};
}

Result<void> make_new_directory(const std::string& path) {
    if (mkdir(path.c_str(), 0777) != 0)
        return failure("create directory", path);
    return {};
}

Result<std::string> real_path(const std::string& path) {
    char* resolved = realpath(path.c_str(), nullptr);
    if (!resolved)
        return failure("open", path);
    std::string result = resolved;
    std::free(resolved);
    return result;
}

Result<FileLock> FileLock::acquire(const std::string& path) {
    int file = open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0666);
    if (file < 0)
        return failure("open", path);
    while (flock(file, LOCK_EX) != 0) {
        if (errno == EINTR)
            continue;
        Error error = failure("lock", path);
        close(file);
        return error;
    }
    return FileLock(file);
}

FileLock::~FileLock() {
    if (file_ >= 0)
        close(file_);
}

std::string current_directory() {
    auto dir = real_path(".");
    return dir ? *dir : ".";
}

std::optional<std::string> variable(const char* name) {
    const char* value = std::getenv(name);
    if (!value)
        return std::nullopt;
    return value;
}

std::optional<std::string> find_program(const std::string& name) {
    std::string dirs = variable("PATH").value_or("/usr/bin:/bin");
    for (std::size_t start = 0; start <= dirs.size();) {
        auto end = std::min(dirs.find(':', start), dirs.size());
        std::string candidate = path::join(dirs.substr(start, end - start), name);
        if (is_executable(candidate))
            return candidate;
        start = end + 1;
    }
    return std::nullopt;
}

static std::vector<char*> arguments(const std::vector<std::string>& command) {
    std::vector<char*> argv;
    for (const auto& arg : command)
        argv.push_back(const_cast<char*>(arg.c_str()));
    argv.push_back(nullptr);
    return argv;
}

static int wait_for(pid_t pid) {
    int status;
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR)
            return 127;
    return WIFSIGNALED(status) ? 128 + WTERMSIG(status) : WEXITSTATUS(status);
}

// In the child process: start the program or report why it cannot be started.
[[noreturn]] static void start(const std::vector<std::string>& command, const std::string& dir) {
    // PWD would be wrong in another directory, and some programs trust it, such as Clang.
    if (dir != ".")
        unsetenv("PWD");
    if (chdir(dir.c_str()) == 0)
        execv(command[0].c_str(), arguments(command).data());
    std::string message = "cannot run '" + command[0] + "': " + std::strerror(errno) + "\n";
    write_all(2, message);
    _exit(127);
}

Result<Output> capture(const std::vector<std::string>& command, const std::string& dir) {
    int out[2], err[2];
    if (pipe(out) != 0 || pipe(err) != 0)
        return failure("run", command[0]);
    pid_t pid = fork();
    if (pid < 0)
        return failure("run", command[0]);
    if (pid == 0) {
        int null = open("/dev/null", O_RDONLY);
        dup2(null, 0);
        dup2(out[1], 1);
        dup2(err[1], 2);
        for (int fd : {null, out[0], out[1], err[0], err[1]})
            if (fd > 2)
                close(fd);
        start(command, dir);
    }
    close(out[1]);
    close(err[1]);
    Output result{};
    // Read both pipes together: the program stops if either of them fills up.
    pollfd fds[2] = {{out[0], POLLIN, 0}, {err[0], POLLIN, 0}};
    std::string* texts[2] = {&result.out, &result.err};
    for (int open_count = 2; open_count > 0;) {
        if (poll(fds, 2, -1) < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        for (int i = 0; i < 2; i++) {
            if (fds[i].fd < 0 || !fds[i].revents)
                continue;
            char buffer[65536];
            ssize_t n = read(fds[i].fd, buffer, sizeof buffer);
            if (n > 0) {
                texts[i]->append(buffer, n);
            } else if (n == 0 || errno != EINTR) {
                fds[i].fd = -1;
                open_count--;
            }
        }
    }
    close(out[0]);
    close(err[0]);
    result.status = wait_for(pid);
    return result;
}

Result<int> run(const std::vector<std::string>& command, const std::string& dir, Stdout out) {
    std::fflush(stdout);
    pid_t pid = fork();
    if (pid < 0)
        return failure("run", command[0]);
    if (pid == 0) {
        if (out == Stdout::to_stderr)
            dup2(2, 1);
        start(command, dir);
    }
    return wait_for(pid);
}

Error execute(const std::vector<std::string>& command) {
    std::fflush(stdout);
    execv(command[0].c_str(), arguments(command).data());
    return failure("run", command[0]);
}

void print(std::string_view text) {
    std::fwrite(text.data(), 1, text.size(), stdout);
}

void print_error(std::string_view text) {
    std::fflush(stdout);
    std::fwrite(text.data(), 1, text.size(), stderr);
}

}  // namespace os
