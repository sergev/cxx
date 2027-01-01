// Memory, clocks and the program on macOS.
module sys;

import core;
import :system;

namespace sys {

core::usize page_size() {
    return usize(getpagesize());
}

Result<void*> map_memory(core::usize size) {
    enum { read = 1, write = 2, is_private = 2, anonymous = 0x1000 };
    void* start = mmap(nullptr, size, read | write, is_private | anonymous, -1, 0);
    if (start == reinterpret_cast<void*>(-1))
        return error_from(*__error());
    return start;
}

void unmap_memory(void* start, core::usize size) {
    if (munmap(start, size) != 0)
        core::panic("unmap_memory: this is not mapped memory");
}

void random_bytes(core::Span<core::u8> buffer) {
    while (!buffer.is_empty()) {
        usize count = core::min(buffer.size(), 256);  // the most that it accepts
        if (getentropy(buffer.data(), count) != 0)
            core::panic("the system has no random numbers");
        buffer = buffer.slice_from(count);
    }
}

static i64 read_clock(int clock) {
    TimeSpec time{};
    clock_gettime(clock, &time);
    return time.seconds * 1'000'000'000 + time.nanoseconds;
}

core::i64 wall_clock() { return read_clock(0); }
core::i64 steady_clock() { return read_clock(6); }

void sleep(core::i64 nanoseconds) {
    if (nanoseconds <= 0)
        return;
    TimeSpec rest{nanoseconds / 1'000'000'000, nanoseconds % 1'000'000'000};
    // After a signal, the system stores how much is left.
    while (nanosleep(&rest, &rest) == -1 && *__error() == 4) {
    }
}

core::usize argument_count() {
    return usize(*_NSGetArgc());
}

core::Str argument(core::usize index, core::Location at) {
    if (index >= argument_count())
        core::panic_index(index, argument_count(), at);
    return core::Str::from_c((*_NSGetArgv())[index]);
}

core::Option<core::Str> environment_entry(core::usize index) {
    char** entries = *_NSGetEnviron();
    for (usize i = 0; entries[i]; i++)
        if (i == index)
            return core::Str::from_c(entries[i]);
    return core::none;
}

void exit(core::i32 status) { ::exit(status); }
void abort() { ::abort(); }

}  // namespace sys
