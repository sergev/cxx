// Programs and pipes on Linux.
module sys;

import core;
import :system;

using core::i16;

namespace sys {

static constexpr int close_on_exec = 0x80000;

i32 process_id() {
    return static_cast<i32>(raw_call(Call::getpid, 0, 0, 0, 0, 0, 0));
}

// Runs in the new process, or in this one for `replace_program`. Returns only on failure.
// Makes only system calls: after starting from a program with several threads, everything else
// may be in the middle of a change.
static i32 execute(const ProgramRequest& request) {
    enum { duplicate_close_on_exec = 1030 };
    // First move the files out of the way, in case one of them is the place of another.
    long files[3] = {request.input.number, request.output.number, request.error.number};
    for (long& file : files) {
        file = raw_call(Call::fcntl, file, duplicate_close_on_exec, 3, 0, 0, 0);
        if (file < 0)
            return static_cast<i32>(-file);
    }
    for (long i = 0; i < 3; i++)
        if (long r = raw_call(Call::dup3, files[i], i, 0, 0, 0, 0); r < 0)
            return static_cast<i32>(-r);
    if (request.directory)
        if (long r = raw_call(Call::chdir, word(request.directory), 0, 0, 0, 0, 0); r < 0)
            return static_cast<i32>(-r);
    auto* environment = request.environment ? request.environment : inherited_environment;
    return static_cast<i32>(-raw_call(Call::execve, word(request.program), word(request.arguments),
                                      word(environment), 0, 0, 0));
}

Error replace_program(const ProgramRequest& request) {
    return error_from(execute(request));
}

Result<Process> start_program(const ProgramRequest& request) {
    // The new process reports a failure through this pipe. On success the system closes it.
    auto pipe = make_pipe();
    if (!pipe)
        return pipe.error();
    constexpr long child_signal = 17;
    auto process = call(Call::clone, child_signal, 0, 0, 0, 0);
    if (process && *process == 0) {
        i32 code = execute(request);
        raw_call(Call::write, pipe->write_end.number, word(&code), sizeof code, 0, 0, 0);
        for (;;)
            raw_call(Call::exit_group, 127, 0, 0, 0, 0, 0);
    }
    (void)close(pipe->write_end);
    i32 code = 0;
    bool failed = false;
    if (process) {
        auto count = read(pipe->read_end, {reinterpret_cast<u8*>(&code), sizeof code});
        failed = count && *count == sizeof code;
    }
    (void)close(pipe->read_end);
    if (!process)
        return process.error();
    Process result{static_cast<i32>(*process)};
    if (failed) {
        (void)wait_for(result);
        return error_from(code);
    }
    return result;
}

static ExitStatus convert(i32 status) {
    i32 signal = status & 0x7f;
    return {signal ? 0 : status >> 8 & 0xff, signal};
}

Result<ExitStatus> wait_for(Process process) {
    i32 status = 0;
    return call(Call::wait4, process.number, &status, 0, 0).map([&](long) { return convert(status); });
}

Result<core::Option<ExitStatus>> try_wait_for(Process process) {
    constexpr int do_not_wait = 1;
    i32 status = 0;
    auto result = call(Call::wait4, process.number, &status, do_not_wait, 0);
    if (!result)
        return result.error();
    if (*result == 0)
        return core::none;
    return convert(status);
}

Result<void> stop(Process process, StopRequest how) {
    auto result = call(Call::kill, process.number, how == StopRequest::ask ? 15 : 9);
    if (!result)
        return result.error();
    return {};
}

Result<Pipe> make_pipe() {
    i32 files[2];
    return call(Call::pipe2, files, close_on_exec).map([&](long) {
        return Pipe{{files[0]}, {files[1]}};
    });
}

Result<usize> write_to_pipe(Handle pipe, Span<const u8> data) {
    // Block the signal, and take it away if it came. Another thread cannot get it, because the
    // system sends it to the one that writes.
    enum { block = 0, set = 2 };
    constexpr long mask_size = 8;
    const u64 mask = u64(1) << (13 - 1);
    u64 old_mask = 0;
    (void)call(Call::rt_sigprocmask, block, &mask, &old_mask, mask_size);
    auto result = write(pipe, data);
    if (!result && result.error() == ErrorKind::broken_pipe && !(old_mask & mask)) {
        const TimeSpec no_time{};
        (void)call(Call::rt_sigtimedwait, &mask, 0, &no_time, mask_size);
    }
    (void)call(Call::rt_sigprocmask, set, &old_mask, 0, mask_size);
    return result;
}

Result<void> set_nonblocking(Handle file, bool nonblocking) {
    enum { get_flags = 3, set_flags = 4, flag = 0x800 };
    auto flags = call(Call::fcntl, file.number, get_flags);
    if (!flags)
        return flags.error();
    long changed = nonblocking ? *flags | flag : *flags & ~long(flag);
    if (auto r = call(Call::fcntl, file.number, set_flags, changed); !r)
        return r.error();
    return {};
}

Result<bool> poll(Span<PollItem> items, i64 timeout) {
    struct Entry {
        i32 file;
        i16 wanted, found;
    };
    enum { readable = 1, writable = 4, failed = 8 | 0x10 | 0x20 };
    constexpr usize most = 64;
    Entry entries[most];
    core::check(items.size() <= most, "too many files for one call of `poll`");
    for (usize i = 0; i < items.size(); i++) {
        const PollItem& item = items[i];
        entries[i] = {item.file.number,
                      static_cast<i16>(item.want_read * readable | item.want_write * writable), 0};
    }
    TimeSpec time{timeout / 1'000'000'000, timeout % 1'000'000'000};
    auto count = call(Call::ppoll, entries, static_cast<long>(items.size()),
                      timeout < 0 ? nullptr : &time, 0, 8);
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
