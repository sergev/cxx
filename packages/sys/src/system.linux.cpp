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

// Destructors to run later, in reverse order. The first block is static; more are added when it
// is full.
struct ExitList {
    struct Entry {
        void (*function)(void*);
        void* argument;
    };
    struct Block {
        static constexpr usize capacity = 255;
        Block* previous;
        usize size;
        Entry entries[capacity];
    };
    static constexpr usize first_capacity = 8;

    Entry first[first_capacity];
    usize first_size;
    Block* last;

    bool add(Entry entry) {
        if (first_size < first_capacity) {
            first[first_size++] = entry;
            return true;
        }
        if (!last || last->size == Block::capacity) {
            auto memory = sys::map_memory(sizeof(Block));
            if (!memory)
                return false;
            auto* block = static_cast<Block*>(*memory);
            block->previous = last;
            last = block;
        }
        last->entries[last->size++] = entry;
        return true;
    }
    // Removes the last entry.
    bool take(Entry& entry) {
        if (last) {
            entry = last->entries[--last->size];
            if (last->size == 0) {
                Block* empty = last;
                last = last->previous;
                sys::unmap_memory(empty, sizeof(Block));
            }
            return true;
        }
        if (first_size == 0)
            return false;
        entry = first[--first_size];
        return true;
    }
};
static constinit ExitList exit_list{};  // for global variables
static constinit sys::Lock exit_list_lock;
static constinit thread_local ExitList thread_exit_list{};

static void run_exit_functions() {
    // A destructor may add more of them, so look again each time.
    for (;;) {
        ExitList::Entry entry;
        {
            sys::Locked locked(exit_list_lock);
            if (!exit_list.take(entry))
                return;
        }
        entry.function(entry.argument);
    }
}

void run_thread_exit_functions() {
    ExitList::Entry entry;
    while (thread_exit_list.take(entry))
        entry.function(entry.argument);
}

extern "C" {

void* __dso_handle = nullptr;

int __cxa_atexit(void (*function)(void*), void* argument, void*) {
    sys::Locked locked(exit_list_lock);
    return exit_list.add({function, argument}) ? 0 : -1;
}

// The same for variables that are `thread_local`.
int __cxa_thread_atexit(void (*function)(void*), void* argument, void*) {
    return thread_exit_list.add({function, argument}) ? 0 : -1;
}

using Initializer = void (*)(int, char**, char**);
extern Initializer __init_array_start[] __attribute__((visibility("hidden")));
extern Initializer __init_array_end[] __attribute__((visibility("hidden")));

int program_main(int, char**) asm("main");

// With --sanitize undefined, a call through a pointer first reads the 8 bytes before the function.
// The first initializer can be at the very start of the code, with no memory before it.
[[noreturn, clang::no_sanitize("function")]] void cxx_start(long* stack) {
    argument_total = static_cast<usize>(stack[0]);
    arguments = reinterpret_cast<char**>(stack + 1);
    inherited_environment = arguments + argument_total + 1;

    char** end = inherited_environment;
    while (*end)
        end++;
    const ProgramHeader* headers = nullptr;
    usize header_count = 0;
    for (long* pair = reinterpret_cast<long*>(end + 1); pair[0] != 0; pair += 2) {
        switch (pair[0]) {
        case 3: headers = reinterpret_cast<const ProgramHeader*>(pair[1]); break;
        case 5: header_count = static_cast<usize>(pair[1]); break;
        case 6: system_page_size = static_cast<usize>(pair[1]); break;
        }
    }
    prepare_main_thread(headers, header_count);

    int count = static_cast<int>(argument_total);
    for (Initializer* f = __init_array_start; f != __init_array_end; f++)
        (*f)(count, arguments, inherited_environment);
    sys::exit(program_main(count, arguments));
}

}  // extern "C"

namespace sys {

void exit(core::i32 status) {
    run_thread_exit_functions();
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
