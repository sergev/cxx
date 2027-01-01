// Other programs, and pipes to talk to them.
export module sys:process;

import core;
import :error;
import :file;

export namespace sys {

// A program started by this one. Only a number, like a Handle.
struct Process {
    core::i32 number;
    friend constexpr bool operator==(Process, Process) = default;
};

// The number of this program itself.
core::i32 process_id();

// What to start. All texts end with a zero byte, and the lists with a null pointer.
struct ProgramRequest {
    const char* program;             // a path
    const char* const* arguments;    // the first one is the name of the program
    const char* const* environment;  // "NAME=value"; or null for that of this program
    const char* directory;           // the current directory of the new program, or null
    Handle input = standard_input;
    Handle output = standard_output;
    Handle error = standard_error;
};

// Starts a program, which gets only the three files of the request. If there is a `directory`, a
// relative path of the program starts there.
Result<Process> start_program(const ProgramRequest& request);
// Runs the program in place of this one. Returns only if that fails; then the standard streams
// may have changed.
Error replace_program(const ProgramRequest& request);

// How a program ended.
struct ExitStatus {
    core::i32 code;    // the argument of `exit`, from 0 to 255
    core::i32 signal;  // what killed it, or 0
};

// Waits until the program ends. Each program can be waited for only once; until then the
// system keeps a record of it.
Result<ExitStatus> wait_for(Process process);
// Does not wait. Returns nothing if the program is still running.
Result<core::Option<ExitStatus>> try_wait_for(Process process);

enum class StopRequest : u8 {
    ask,    // the program may save its work first, or refuse
    force,  // it ends at once
};
Result<void> stop(Process process, StopRequest how);

// What is written at one end can be read at the other. Programs started by this one get only
// the ends that their request names.
struct Pipe {
    Handle read_end, write_end;
};
Result<Pipe> make_pipe();
// Like `write`, but if nobody reads the other end any more, always fails with "broken pipe".
// With `write`, the system then may also kill the program.
Result<usize> write_to_pipe(Handle pipe, Span<const u8> data);

// If set, operations that would have to wait fail with "would block" instead.
Result<void> set_nonblocking(Handle file, bool nonblocking);

// A file to wait for.
struct PollItem {
    Handle file;      // may be {-1}, which is never ready
    bool want_read;
    bool want_write;
    // The answers. Both are also true if the operation would fail or is at the end of the data.
    bool can_read = false;
    bool can_write = false;
};
// Waits until at least one of the files is ready, or the time in nanoseconds has passed. A
// negative time means forever. Returns whether any file is ready.
Result<bool> poll(Span<PollItem> items, i64 timeout = -1);

}  // namespace sys
