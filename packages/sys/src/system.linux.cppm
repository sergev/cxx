// Not exported: system calls of the Linux kernel. Their numbers depend on the processor.
module sys:system;

import core;
import :error;
import :file;
import :socket;

using core::i32, core::i64, core::u16, core::u32, core::u64, core::isize, core::usize;

#if defined(__aarch64__)

enum class Call : long {
    getcwd = 17, dup3 = 24, fcntl = 25, ioctl = 29, flock = 32, mkdirat = 34, unlinkat = 35,
    symlinkat = 36, renameat = 38, ftruncate = 46, chdir = 49, fchmodat = 53, openat = 56, close = 57, pipe2 = 59,
    getdents64 = 61, lseek = 62, read = 63, write = 64, ppoll = 73, readlinkat = 78, fsync = 82,
    exit = 93, exit_group = 94, futex = 98, nanosleep = 101, clock_gettime = 113,
    sched_getaffinity = 123, sched_yield = 124, kill = 129, tgkill = 131, rt_sigaction = 134,
    rt_sigprocmask = 135,
    rt_sigtimedwait = 137, getpid = 172, gettid = 178, socket = 198, bind = 200, listen = 201,
    connect = 203, getsockname = 204, getpeername = 205, sendto = 206, recvfrom = 207,
    setsockopt = 208, getsockopt = 209, shutdown = 210, munmap = 215, clone = 220, execve = 221,
    mmap = 222, mprotect = 226, accept4 = 242, wait4 = 260, getrandom = 278, statx = 291,
};

inline long raw_call(Call number, long a, long b, long c, long d, long e, long f) {
    register long x8 asm("x8") = static_cast<long>(number);
    register long x0 asm("x0") = a;
    register long x1 asm("x1") = b;
    register long x2 asm("x2") = c;
    register long x3 asm("x3") = d;
    register long x4 asm("x4") = e;
    register long x5 asm("x5") = f;
    asm volatile("svc #0"
                 : "+r"(x0)
                 : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5)
                 : "memory", "cc");
    return x0;
}

#elif defined(__x86_64__)

enum class Call : long {
    read = 0, write = 1, close = 3, lseek = 8, mmap = 9, mprotect = 10, munmap = 11,
    rt_sigaction = 13, rt_sigprocmask = 14, ioctl = 16, sched_yield = 24, nanosleep = 35, getpid = 39, socket = 41,
    connect = 42, sendto = 44, recvfrom = 45, shutdown = 48, bind = 49, listen = 50,
    getsockname = 51, getpeername = 52, setsockopt = 54, getsockopt = 55, clone = 56, execve = 59,
    exit = 60, wait4 = 61, kill = 62, fcntl = 72, flock = 73, fsync = 74, ftruncate = 77, getcwd = 79, chdir = 80,
    rt_sigtimedwait = 128, arch_prctl = 158, gettid = 186, futex = 202, sched_getaffinity = 204,
    getdents64 = 217, clock_gettime = 228, exit_group = 231, tgkill = 234, openat = 257,
    mkdirat = 258, unlinkat = 263, renameat = 264, symlinkat = 266, readlinkat = 267,
    fchmodat = 268, ppoll = 271, accept4 = 288, dup3 = 292, pipe2 = 293, getrandom = 318,
    statx = 332,
};

inline long raw_call(Call number, long a, long b, long c, long d, long e, long f) {
    register long r10 asm("r10") = d;
    register long r8 asm("r8") = e;
    register long r9 asm("r9") = f;
    long result;
    asm volatile("syscall"
                 : "=a"(result)
                 : "a"(static_cast<long>(number)), "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8), "r"(r9)
                 : "rcx", "r11", "memory");
    return result;
}

#endif

inline long word(const void* pointer) { return reinterpret_cast<long>(pointer); }
inline long word(long number) { return number; }

// "The current directory", for calls that take a path relative to an open directory.
inline constexpr int here = -100;

struct TimeSpec {
    i64 seconds;
    i64 nanoseconds;
};

namespace sys {
// Starts to connect a socket that does not wait. Then `take_socket_error` tells the result.
Result<void> start_connecting(Handle socket, const SocketAddress& address);
Result<void> take_socket_error(Handle socket);

// For catch_signal. The first two are called while a signal interrupts a thread.
void note_signal(i32 number);
void write_byte_in_handler(int file);
Result<bool> install_handler(int number);
void restore_handler(int number);
}  // namespace sys

// A part of the program file, as the system loaded it.
struct ProgramHeader {
    u32 type, flags;
    usize offset, address, physical_address, file_size, memory_size, align;
};

// Gives the first thread its variables. Nothing before this may use them.
void prepare_main_thread(const ProgramHeader* headers, usize count);
// Runs the destructors of variables of the current thread.
void run_thread_exit_functions();

// "NAME=value" for each variable, and a null at the end.
inline char** inherited_environment;

// The result of statx, which is the same on every processor.
struct Stat {
    struct Time {
        i64 seconds;
        u32 nanoseconds;
        i32 spare;
    };
    u32 mask, block_size;
    u64 attributes;
    u32 links, user, group;
    u16 mode, spare;
    u64 inode, size, blocks, attributes_mask;
    Time accessed, created, changed, modified;
    u64 rest[16];
};
static_assert(sizeof(Stat) == 256);

sys::Error error_from(i32 code) {
    using enum sys::ErrorKind;
    switch (code) {
    case 1: case 13: return {permission_denied, code};
    case 2: return {not_found, code};
    case 4: return {interrupted, code};
    case 11: return {would_block, code};
    case 12: return {out_of_memory, code};
    case 17: return {already_exists, code};
    case 20: return {not_directory, code};
    case 21: return {is_directory, code};
    case 22: case 36: return {invalid_input, code};
    case 23: case 24: return {too_many_files, code};
    case 28: case 122: return {no_space, code};
    case 30: return {read_only, code};
    case 32: return {broken_pipe, code};
    case 38: case 95: return {unsupported, code};
    case 39: return {directory_not_empty, code};
    case 40: return {too_many_links, code};
    case 90: return {invalid_input, code};
    case 97: return {unsupported, code};
    case 98: return {address_in_use, code};
    case 99: return {address_not_available, code};
    case 100: case 101: case 112: case 113: return {unreachable, code};
    case 103: case 104: return {connection_reset, code};
    case 107: return {not_connected, code};
    case 111: return {connection_refused, code};
    case 115: return {would_block, code};
    case 110: return {timed_out, code};
    default: return {other, code};
    }
}

// Makes a system call, and again if a signal interrupts it.
template <class... Args>
sys::Result<long> call(Call number, Args... args) {
    long all[6] = {word(args)...};
    for (;;) {
        long result = raw_call(number, all[0], all[1], all[2], all[3], all[4], all[5]);
        if (result >= 0 || result < -4095)
            return result;
        if (result != -4)
            return error_from(static_cast<i32>(-result));
    }
}
