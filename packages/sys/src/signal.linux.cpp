// Signals on Linux, without libc.
module sys;

import core;
import :system;

#if defined(__x86_64__)
// Where the function that handles a signal returns to. For aarch64, the kernel has this itself.
extern "C" void cxx_signal_return();
asm(R"(
.text
.globl cxx_signal_return
.type cxx_signal_return, @function
cxx_signal_return:
    mov $15, %eax
    syscall
)");
#endif

namespace sys {

// What the kernel expects, which differs from the structure of the C library.
struct SignalAction {
    void (*handler)(int);
    unsigned long flags;
    void (*return_to)();
    u64 mask;
};

static constexpr long mask_size = 8;

static void handle(int number) { note_signal(number); }

void write_byte_in_handler(int file) {
    const u8 byte = 0;
    raw_call(Call::write, file, word(&byte), 1, 0, 0, 0);  // if it is full, it can be read anyway
}

// Returns false if the signal is ignored.
Result<bool> install_handler(int number) {
    constexpr unsigned long restart = 0x1000'0000;  // calls of the system go on
    SignalAction action{handle, restart, nullptr, 0}, old{};
#if defined(__x86_64__)
    constexpr unsigned long has_return = 0x0400'0000;
    action.flags |= has_return;
    action.return_to = cxx_signal_return;
#endif
    if (auto r = call(Call::rt_sigaction, number, 0, &old, mask_size); !r)
        return r.error();
    if (word(reinterpret_cast<const void*>(old.handler)) == 1)
        return false;
    if (auto r = call(Call::rt_sigaction, number, &action, 0, mask_size); !r)
        return r.error();
    return true;
}

void restore_handler(int number) {
    const SignalAction action{};
    (void)call(Call::rt_sigaction, number, &action, 0, mask_size);
}

}  // namespace sys
