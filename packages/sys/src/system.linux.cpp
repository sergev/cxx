// Startup, memory and clocks on Linux, without libc.
module sys;

import core;
import :system;

// Startup. The kernel leaves on the stack: the number of arguments, pointers to them, a
// null, pointers to the environment, a null, and pairs of numbers about the system.

#if defined(__aarch64__)
asm(R"(
.text
.globl _start
.type _start, %function
_start:
    mov x29, #0
    mov x30, #0
    mov x0, sp
    and sp, x0, #-16
    bl cxx_start
)");
#elif defined(__x86_64__)
asm(R"(
.text
.globl _start
.type _start, @function
_start:
    xor %ebp, %ebp
    mov %rsp, %rdi
    and $-16, %rsp
    call cxx_start
)");
#endif

static usize argument_total;
static char** arguments;
static usize system_page_size = 4096;

// Destructors of global variables, to run in reverse order. The first block is static; more
// are added when it is full.
struct ExitBlock {
    struct Entry {
        void (*function)(void*);
        void* argument;
    };
    static constexpr usize capacity = 255;

    ExitBlock* previous;
    usize size;
    Entry entries[capacity];
};
static ExitBlock first_exit_block;
static ExitBlock* exit_block = &first_exit_block;

static void run_exit_functions() {
    // A destructor may add more of them, so look again each time.
    for (;;) {
        if (exit_block->size > 0) {
            auto entry = exit_block->entries[--exit_block->size];
            entry.function(entry.argument);
        } else if (exit_block->previous) {
            exit_block = exit_block->previous;
        } else {
            return;
        }
    }
}

extern "C" {

void* __dso_handle = nullptr;

int __cxa_atexit(void (*function)(void*), void* argument, void*) {
    if (exit_block->size == ExitBlock::capacity) {
        auto memory = sys::map_memory(sizeof(ExitBlock));
        if (!memory)
            return -1;
        auto* block = static_cast<ExitBlock*>(*memory);
        block->previous = exit_block;
        exit_block = block;
    }
    exit_block->entries[exit_block->size++] = {function, argument};
    return 0;
}

using Initializer = void (*)(int, char**, char**);
extern Initializer __init_array_start[] __attribute__((visibility("hidden")));
extern Initializer __init_array_end[] __attribute__((visibility("hidden")));

int program_main(int, char**) asm("main");

[[noreturn]] void cxx_start(long* stack) {
    argument_total = static_cast<usize>(stack[0]);
    arguments = reinterpret_cast<char**>(stack + 1);
    inherited_environment = arguments + argument_total + 1;

    char** end = inherited_environment;
    while (*end)
        end++;
    constexpr long page_size_key = 6;
    for (long* pair = reinterpret_cast<long*>(end + 1); pair[0] != 0; pair += 2)
        if (pair[0] == page_size_key)
            system_page_size = static_cast<usize>(pair[1]);

    int count = static_cast<int>(argument_total);
    for (Initializer* f = __init_array_start; f != __init_array_end; f++)
        (*f)(count, arguments, inherited_environment);
    sys::exit(program_main(count, arguments));
}

}  // extern "C"

namespace sys {

void exit(core::i32 status) {
    run_exit_functions();
    for (;;)
        raw_call(Call::exit_group, status, 0, 0, 0, 0, 0);
}

void abort() {
    constexpr long abort_signal = 6;
    long process = raw_call(Call::getpid, 0, 0, 0, 0, 0, 0);
    long thread = raw_call(Call::gettid, 0, 0, 0, 0, 0, 0);
    raw_call(Call::tgkill, process, thread, abort_signal, 0, 0, 0);
    __builtin_trap();  // if the signal is ignored
}

core::usize argument_count() {
    return argument_total;
}

core::Str argument(core::usize index, core::Location at) {
    if (index >= argument_total)
        core::panic_index(index, argument_total, at);
    return core::Str::from_c(arguments[index]);
}

core::Option<core::Str> environment_entry(core::usize index) {
    for (usize i = 0; inherited_environment[i]; i++)
        if (i == index)
            return core::Str::from_c(inherited_environment[i]);
    return core::none;
}

core::usize page_size() {
    return system_page_size;
}

Result<void*> map_memory(core::usize size) {
    enum { read = 1, write = 2, is_private = 2, anonymous = 0x20 };
    return call(Call::mmap, 0, static_cast<long>(size), read | write, is_private | anonymous, -1, 0)
        .map([](long start) { return reinterpret_cast<void*>(start); });
}

void unmap_memory(void* start, core::usize size) {
    if (!call(Call::munmap, start, static_cast<long>(size)))
        core::panic("unmap_memory: this is not mapped memory");
}

void random_bytes(core::Span<core::u8> buffer) {
    while (!buffer.is_empty()) {
        auto count = call(Call::getrandom, buffer.data(), static_cast<long>(buffer.size()), 0);
        if (!count)
            core::panic("the system has no random numbers");
        buffer = buffer.slice_from(usize(*count));
    }
}

static i64 read_clock(int clock) {
    TimeSpec time{};
    raw_call(Call::clock_gettime, clock, word(&time), 0, 0, 0, 0);
    return time.seconds * 1'000'000'000 + time.nanoseconds;
}

core::i64 wall_clock() { return read_clock(0); }
core::i64 steady_clock() { return read_clock(1); }

void sleep(core::i64 nanoseconds) {
    if (nanoseconds <= 0)
        return;
    TimeSpec rest{nanoseconds / 1'000'000'000, nanoseconds % 1'000'000'000};
    // After a signal, the system stores how much is left.
    while (raw_call(Call::nanosleep, word(&rest), word(&rest), 0, 0, 0, 0) == -4) {
    }
}

}  // namespace sys
