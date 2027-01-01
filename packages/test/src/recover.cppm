// Returns from the middle of a function, so that a panic ends one test and not all of them.
// Destructors do not run, so whatever the test owned is leaked.
export module test:recover;

// Calls function(argument) and returns 0. First saves the registers on the stack and the
// address of that place in *saved. escape(*saved) makes the call return 1 instead.
extern "C" int call_protected(void (*function)(void*), void* argument,
                              void** saved) asm("cxx_test_call_protected");
extern "C" [[noreturn]] void escape(void* saved) asm("cxx_test_escape");

#if defined(__aarch64__)
asm(R"(
.text
.p2align 2
.globl cxx_test_call_protected
cxx_test_call_protected:
    stp x29, x30, [sp, #-160]!
    mov x29, sp
    stp x19, x20, [sp, #16]
    stp x21, x22, [sp, #32]
    stp x23, x24, [sp, #48]
    stp x25, x26, [sp, #64]
    stp x27, x28, [sp, #80]
    stp d8, d9, [sp, #96]
    stp d10, d11, [sp, #112]
    stp d12, d13, [sp, #128]
    stp d14, d15, [sp, #144]
    mov x9, sp
    str x9, [x2]
    mov x9, x0
    mov x0, x1
    blr x9
    mov w0, #0
.Lcxx_test_return:
    ldp x19, x20, [sp, #16]
    ldp x21, x22, [sp, #32]
    ldp x23, x24, [sp, #48]
    ldp x25, x26, [sp, #64]
    ldp x27, x28, [sp, #80]
    ldp d8, d9, [sp, #96]
    ldp d10, d11, [sp, #112]
    ldp d12, d13, [sp, #128]
    ldp d14, d15, [sp, #144]
    ldp x29, x30, [sp], #160
    ret
.globl cxx_test_escape
cxx_test_escape:
    mov sp, x0
    mov w0, #1
    b .Lcxx_test_return
)");
#elif defined(__x86_64__)
asm(R"(
.text
.globl cxx_test_call_protected
cxx_test_call_protected:
    push %rbp
    push %rbx
    push %r12
    push %r13
    push %r14
    push %r15
    sub $8, %rsp
    mov %rsp, (%rdx)
    mov %rdi, %rax
    mov %rsi, %rdi
    call *%rax
    xor %eax, %eax
.Lcxx_test_return:
    add $8, %rsp
    pop %r15
    pop %r14
    pop %r13
    pop %r12
    pop %rbx
    pop %rbp
    ret
.globl cxx_test_escape
cxx_test_escape:
    mov %rdi, %rsp
    mov $1, %eax
    jmp .Lcxx_test_return
)");
#endif

inline constinit thread_local void* saved_place = nullptr;

// Whether this thread is inside run_protected.
export inline bool is_protected() {
    return saved_place != nullptr;
}

// Runs a function in the current thread. Returns false if it was left through `leave`. Calls may be nested.
export template <class F>
bool run_protected(F&& function) {
    void* outer = saved_place;
    bool finished = call_protected([](void* f) { (*static_cast<__remove_reference_t(F)*>(f))(); },
                                   const_cast<void*>(static_cast<const volatile void*>(
                                       __builtin_addressof(function))),
                                   &saved_place) == 0;
    saved_place = outer;
    return finished;
}

// Ends the innermost run_protected.
export [[noreturn]] inline void leave() {
    escape(saved_place);
}
