// Threads on Linux, without libc.
module sys;

import core;
import :system;

using core::u8;

// Starts a thread, which calls cxx_thread_main(state) on its own stack. The arguments are in the
// order of the aarch64 system call.
extern "C" long cxx_clone(long flags, void* stack, i32* id, void* thread_pointer, i32* id_to_clear,
                          void* state);

#if defined(__aarch64__)
asm(R"(
.text
.globl cxx_clone
.type cxx_clone, %function
cxx_clone:
    str x5, [x1, #-16]!
    mov x8, #220
    svc #0
    cbz x0, .Lcxx_new_thread
    ret
.Lcxx_new_thread:
    mov x29, #0
    mov x30, #0
    ldr x0, [sp]
    bl cxx_thread_main
    brk #1
)");
#elif defined(__x86_64__)
asm(R"(
.text
.globl cxx_clone
.type cxx_clone, @function
cxx_clone:
    sub $16, %rsi
    mov %r9, (%rsi)
    mov %r8, %r10
    mov %rcx, %r8
    mov $56, %eax
    syscall
    test %rax, %rax
    jz .Lcxx_new_thread
    ret
.Lcxx_new_thread:
    xor %ebp, %ebp
    mov (%rsp), %rdi
    call cxx_thread_main
    ud2
)");
#endif

// Thread-local storage. The program file contains the initial values of all variables that are
// `thread_local`, and every thread gets a copy. The compiler finds it through a register, the
// thread pointer. What is where is fixed by the conventions of each processor.
struct TlsTemplate {
    const u8* start = nullptr;
    usize file_size = 0, size = 0, align = 16;
    usize address = 0;  // which the linker assumed
};
// This is set before global variables are initialized, so it must not be one that needs it.
static constinit TlsTemplate tls_template;

static usize round_up(usize value, usize unit) {
    return (value + unit - 1) & ~(unit - 1);
}

// How much memory a thread needs, including gaps for the alignment.
static usize tls_memory_size() {
    return tls_template.size + 3 * tls_template.align + 32;
}

// Fills the memory, which must be zero, and returns the thread pointer.
static void* make_tls(void* memory) {
    const auto& t = tls_template;
    usize start = reinterpret_cast<usize>(memory);
#if defined(__aarch64__)
    // The pointer, 16 bytes for the system library, a gap, the variables
    usize pointer = round_up(start, t.align);
    usize variables = pointer + 16 + ((t.address - 16) & (t.align - 1));
#elif defined(__x86_64__)
    // The variables, a gap, the pointer. There, it points to itself.
    usize pointer = round_up(start + t.size + t.align, t.align);
    usize variables = pointer - t.size - ((-t.address - t.size) & (t.align - 1));
    *reinterpret_cast<usize*>(pointer) = pointer;
#endif
    __builtin_memcpy(reinterpret_cast<void*>(variables), t.start, t.file_size);
    return reinterpret_cast<void*>(pointer);
}

// Finds the initial values, and gives the first thread its copy.
void prepare_main_thread(const ProgramHeader* headers, usize count) {
    constexpr u32 tls_segment = 7;
    for (usize i = 0; i < count; i++) {
        const ProgramHeader& h = headers[i];
        if (h.type == tls_segment)
            tls_template = {reinterpret_cast<const u8*>(h.address), h.file_size, h.memory_size,
                            core::max(h.align, 16), h.address};
    }
    alignas(64) static u8 buffer[1024];
    void* memory = buffer;
    if (tls_memory_size() > sizeof buffer) {
        auto pages = sys::map_memory(tls_memory_size());
        if (!pages)
            sys::abort();
        memory = *pages;
    }
    void* pointer = make_tls(memory);
#if defined(__aarch64__)
    asm volatile("msr tpidr_el0, %0" : : "r"(pointer));
#elif defined(__x86_64__)
    constexpr long set_thread_pointer = 0x1002;
    raw_call(Call::arch_prctl, set_thread_pointer, word(pointer), 0, 0, 0, 0);
#endif
}

// At the upper end of the memory of a thread, which starts with a page that cannot be used, and
// the stack.
struct ThreadState {
    void (*function)(void*);
    void* argument;
    i32 id;  // the system sets it to 0 at the end of the thread
    void* memory;
    usize size;
};

extern "C" [[noreturn]] void cxx_thread_main(ThreadState* state) {
    state->function(state->argument);
    run_thread_exit_functions();
    for (;;)
        raw_call(Call::exit, 0, 0, 0, 0, 0, 0);
}

namespace sys {

Result<Thread> start_thread(void (*function)(void*), void* argument, core::usize stack_size) {
    usize page = page_size();
    usize upper = round_up(sizeof(ThreadState), 64) + tls_memory_size();
    usize size = page + round_up(core::max(stack_size, 4 * page) + upper, page);
    auto memory = map_memory(size);
    if (!memory)
        return memory.error();
    u8* start = static_cast<u8*>(*memory);
    // Using more than the stack must stop the program, and not change other memory.
    constexpr int no_access = 0;
    (void)call(Call::mprotect, start, static_cast<long>(page), no_access);
    u8* end = start + size;
    auto* state = ::new (end - round_up(sizeof(ThreadState), 64))
        ThreadState{function, argument, 1, start, size};
    u8* tls = end - upper;
    void* stack = reinterpret_cast<void*>(reinterpret_cast<usize>(tls) & ~usize(15));

    // Share memory, files and everything else; set the thread pointer; store the number, and
    // clear it at the end.
    constexpr long flags = 0x100 | 0x200 | 0x400 | 0x800 | 0x10000 | 0x40000 | 0x80000 | 0x100000 |
                           0x200000;
    long result = cxx_clone(flags, stack, &state->id, make_tls(tls), &state->id, state);
    if (result < 0) {
        unmap_memory(start, size);
        return error_from(static_cast<i32>(-result));
    }
    return Thread{state};
}

void join_thread(Thread thread) {
    auto& state = *static_cast<ThreadState*>(thread.state);
    constexpr int wait = 0;  // the system wakes only those who wait in this way
    while (i32 id = __atomic_load_n(&state.id, __ATOMIC_ACQUIRE))
        raw_call(Call::futex, word(&state.id), wait, id, 0, 0, 0);
    unmap_memory(state.memory, state.size);
}

core::usize processor_count() {
    u64 processors[128] = {};
    auto size = call(Call::sched_getaffinity, 0, static_cast<long>(sizeof processors), processors);
    usize count = 0;
    for (u64 bits : processors)
        count += static_cast<usize>(__builtin_popcountg(bits));
    return size && count > 0 ? count : 1;
}

void yield_thread() { raw_call(Call::sched_yield, 0, 0, 0, 0, 0, 0); }

// Only threads of this program use the address.
enum { futex_wait = 128 | 0, futex_wake = 128 | 1 };

bool wait_on(const u32& value, u32 expected, i64 timeout) {
    constexpr long timed_out = -110;
    TimeSpec time{timeout / 1'000'000'000, timeout % 1'000'000'000};
    return raw_call(Call::futex, word(&value), futex_wait, static_cast<long>(expected),
                    timeout < 0 ? 0 : word(&time), 0, 0) != timed_out;
}

void wake_one(const u32& value) { raw_call(Call::futex, word(&value), futex_wake, 1, 0, 0, 0); }
void wake_all(const u32& value) {
    raw_call(Call::futex, word(&value), futex_wake, core::max_of<i32>, 0, 0, 0);
}

}  // namespace sys
