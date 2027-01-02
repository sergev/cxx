// Programs and pipes on macOS.
module sys;

import core;
import :system;

namespace sys {

i32 process_id() { return getpid(); }

static const char* const* environment_of(const ProgramRequest& request) {
    return request.environment ? request.environment : *_NSGetEnviron();
}

enum { duplicate_close_on_exec = 67, set_descriptor_flags = 2, set_no_signal = 73 };

// Copies of the three files with numbers above those of the standard streams, so that none of
// them is the place of another.
struct CopiedFiles {
    int numbers[3] = {-1, -1, -1};
    i32 error = 0;

    explicit CopiedFiles(const ProgramRequest& request) {
        const Handle files[3] = {request.input, request.output, request.error};
        for (int i = 0; i < 3 && !error; i++) {
            numbers[i] = fcntl(files[i].number, duplicate_close_on_exec, 3);
            if (numbers[i] == -1)
                error = *__error();
        }
    }
    ~CopiedFiles() {
        for (int number : numbers)
            if (number != -1)
                (void)::close(number);
    }
};

Result<Process> start_program(const ProgramRequest& request) {
    CopiedFiles files(request);
    if (files.error)
        return error_from(files.error);
    void* actions;
    void* attributes;
    if (int code = posix_spawn_file_actions_init(&actions))
        return error_from(code);
    if (int code = posix_spawnattr_init(&attributes)) {
        posix_spawn_file_actions_destroy(&actions);
        return error_from(code);
    }
    // Close everything else, even files that another thread is just opening.
    constexpr short close_by_default = 0x4000;
    int code = posix_spawnattr_setflags(&attributes, close_by_default);
    for (int i = 0; i < 3 && !code; i++)
        code = posix_spawn_file_actions_adddup2(&actions, files.numbers[i], i);
    if (request.directory && !code)
        code = posix_spawn_file_actions_addchdir_np(&actions, request.directory);
    Process process{};
    if (!code)
        code = posix_spawn(&process.number, request.program, &actions, &attributes,
                           request.arguments, environment_of(request));
    posix_spawnattr_destroy(&attributes);
    posix_spawn_file_actions_destroy(&actions);
    if (code)
        return error_from(code);
    return process;
}

Error replace_program(const ProgramRequest& request) {
    CopiedFiles files(request);
    if (files.error)
        return error_from(files.error);
    for (int i = 0; i < 3; i++)
        if (dup2(files.numbers[i], i) == -1)
            return error_from(*__error());
    if (request.directory && chdir(request.directory) == -1)
        return error_from(*__error());
    execve(request.program, request.arguments, environment_of(request));
    return error_from(*__error());
}

static ExitStatus convert(int status) {
    int signal = status & 0x7f;
    return {signal ? 0 : status >> 8 & 0xff, signal};
}

Result<ExitStatus> wait_for(Process process) {
    int status = 0;
    return call([&] { return waitpid(process.number, &status, 0); }).map([&](int) {
        return convert(status);
    });
}

Result<core::Option<ExitStatus>> try_wait_for(Process process) {
    constexpr int do_not_wait = 1;
    int status = 0;
    auto result = call([&] { return waitpid(process.number, &status, do_not_wait); });
    if (!result)
        return result.error();
    if (*result == 0)
        return core::none;
    return convert(status);
}

Result<void> stop(Process process, StopRequest how) {
    if (kill(process.number, how == StopRequest::ask ? 15 : 9) == -1)
        return error_from(*__error());
    return {};
}

Result<Pipe> make_pipe() {
    int files[2];
    if (pipe(files) == -1)
        return error_from(*__error());
    for (int file : files)
        (void)fcntl(file, set_descriptor_flags, 1);  // close on exec
    return Pipe{{files[0]}, {files[1]}};
}

Result<usize> write_to_pipe(Handle pipe, Span<const u8> data) {
    (void)fcntl(pipe.number, set_no_signal, 1);
    return write(pipe, data);
}

Result<void> set_nonblocking(Handle file, bool nonblocking) {
    enum { get_flags = 3, set_flags = 4, flag = 4 };
    int flags = fcntl(file.number, get_flags);
    if (flags == -1 ||
        fcntl(file.number, set_flags, nonblocking ? flags | flag : flags & ~flag) == -1)
        return error_from(*__error());
    return {};
}

Result<bool> poll(Span<PollItem> items, i64 timeout) {
    enum { readable = 1, writable = 4, failed = 8 | 0x10 | 0x20 };
    constexpr usize most = 64;
    PollEntry entries[most];
    core::check(items.size() <= most, "too many files for one call of `poll`");
    for (usize i = 0; i < items.size(); i++) {
        const PollItem& item = items[i];
        entries[i] = {item.file.number,
                      static_cast<short>(item.want_read * readable | item.want_write * writable), 0};
    }
    // After a signal, only the rest of the time is left.
    const i64 start = timeout > 0 ? steady_clock() : 0;
    auto count = call([&] {
        i64 rest = timeout > 0 ? core::max(timeout - (steady_clock() - start), 0) : timeout;
        // The system counts in milliseconds. Round up, so as not to return too early.
        i64 milliseconds = rest < 0 ? -1 : rest / 1'000'000 + (rest % 1'000'000 != 0);
        int limit = static_cast<int>(core::min(milliseconds, core::max_of<i32>));
        return ::poll(entries, static_cast<u32>(items.size()), limit);
    });
    if (!count)
        return count.error();
    for (usize i = 0; i < items.size(); i++) {
        PollItem& item = items[i];
        item.can_read = item.want_read && (entries[i].found & (readable | failed));
        item.can_write = item.want_write && (entries[i].found & (writable | failed));
    }
    return *count > 0;
}

}  // namespace sys
