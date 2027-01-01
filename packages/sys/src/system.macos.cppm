// Not exported: the functions of libSystem that `sys` uses. There are no headers, so they
// are declared here; the numbers come from the macOS SDK.
module sys:system;

import core;
import :error;

using core::i32, core::i64, core::u16, core::u32, core::u64, core::u8, core::isize, core::usize;

struct TimeSpec {
    i64 seconds;
    i64 nanoseconds;
};

struct Stat {
    i32 device;
    u16 mode;
    u16 links;
    u64 inode;
    u32 user, group;
    i32 special_device;
    TimeSpec accessed, modified, changed, created;
    i64 size;
    i64 blocks;
    i32 block_size;
    u32 flags, generation;
    i32 spare;
    i64 more_spare[2];
};
static_assert(sizeof(Stat) == 144);

struct ThreadAttributes {
    long signature;
    char rest[56];
};

struct PollEntry {
    i32 file;
    short wanted, found;
};

struct Dirent {
    u64 inode;
    u64 position;
    u16 entry_size;
    u16 name_size;
    u8 type;
    char name[1024];
};

extern "C" {
int* __error();
// Variadic functions must be declared as such: they take these arguments differently.
int open(const char* path, int flags, ...);
int close(int file);
isize read(int file, void* buffer, usize size);
isize write(int file, const void* data, usize size);
i64 lseek(int file, i64 offset, int from);
int isatty(int file);
int fstat(int file, Stat* result);
int stat(const char* path, Stat* result);
int lstat(const char* path, Stat* result);
int unlink(const char* path);
int mkdir(const char* path, u16 mode);
int rmdir(const char* path);
int rename(const char* from, const char* to);
isize readlink(const char* path, char* buffer, usize size);
int symlink(const char* target, const char* path);
int chmod(const char* path, u16 mode);
int fsync(int file);
int flock(int file, int operation);
char* getcwd(char* buffer, usize size);
void* opendir(const char* path);
Dirent* readdir(void* directory);
int closedir(void* directory);
int dirfd(void* directory);
int fstatat(int directory, const char* path, Stat* result, int flags);
int getentropy(void* buffer, usize size);
int pipe(int* files);
int fcntl(int file, int command, ...);
int chdir(const char* path);
int dup2(int from, int to);
int poll(PollEntry* entries, u32 count, int timeout);
int posix_spawn(int* process, const char* path, void* const* actions, void* const* attributes,
                const char* const* arguments, const char* const* environment);
int posix_spawnattr_init(void** attributes);
int posix_spawnattr_setflags(void** attributes, short flags);
int posix_spawnattr_destroy(void** attributes);
int posix_spawn_file_actions_init(void** actions);
int posix_spawn_file_actions_adddup2(void** actions, int from, int to);
int posix_spawn_file_actions_addinherit_np(void** actions, int file);
int posix_spawn_file_actions_addchdir_np(void** actions, const char* path);
int posix_spawn_file_actions_destroy(void** actions);
int execve(const char* path, const char* const* arguments, const char* const* environment);
int waitpid(int process, int* status, int options);
int kill(int process, int signal);
int getpid();
int pthread_attr_init(ThreadAttributes* attributes);
int pthread_attr_setstacksize(ThreadAttributes* attributes, usize size);
int pthread_attr_destroy(ThreadAttributes* attributes);
int pthread_create(void** thread, const ThreadAttributes* attributes, void* (*function)(void*),
                   void* argument);
int pthread_join(void* thread, void** result);
int sched_yield();
long sysconf(int name);
// These exist since macOS 14.4.
int os_sync_wait_on_address(void* address, u64 value, usize size, u32 flags);
int os_sync_wait_on_address_with_timeout(void* address, u64 value, usize size, u32 flags,
                                         u32 clock, u64 timeout);
int os_sync_wake_by_address_any(void* address, usize size, u32 flags);
int os_sync_wake_by_address_all(void* address, usize size, u32 flags);
void* mmap(void* start, usize size, int protection, int flags, int file, i64 offset);
int munmap(void* start, usize size);
int getpagesize();
int clock_gettime(int clock, TimeSpec* result);
int nanosleep(const TimeSpec* time, TimeSpec* rest);
int* _NSGetArgc();
char*** _NSGetArgv();
char*** _NSGetEnviron();
[[noreturn]] void exit(int status);
[[noreturn]] void abort();
}

sys::Error error_from(i32 code) {
    using enum sys::ErrorKind;
    switch (code) {
    case 1: case 13: return {permission_denied, code};
    case 2: return {not_found, code};
    case 4: return {interrupted, code};
    case 12: return {out_of_memory, code};
    case 17: return {already_exists, code};
    case 20: return {not_directory, code};
    case 21: return {is_directory, code};
    case 22: case 63: return {invalid_input, code};
    case 23: case 24: return {too_many_files, code};
    case 28: case 69: return {no_space, code};
    case 30: return {read_only, code};
    case 32: return {broken_pipe, code};
    case 35: return {would_block, code};
    case 45: case 78: case 102: return {unsupported, code};
    case 62: return {too_many_links, code};
    case 60: return {timed_out, code};
    case 66: return {directory_not_empty, code};
    default: return {other, code};
    }
}

// Calls a function that returns -1 on failure, and again if a signal interrupts it.
template <class F>
auto call(F function) -> sys::Result<decltype(function())> {
    for (;;) {
        auto result = function();
        if (result != -1)
            return result;
        if (i32 code = *__error(); code != 4)
            return error_from(code);
    }
}
