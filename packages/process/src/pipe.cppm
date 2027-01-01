// Talking to a program while it runs.
export module process:pipe;

import core;
import io;
import sys;

export namespace process {

using core::Span, core::Str, core::u8, core::usize;
using io::Result;

// Reads what a program writes. At the end when the program has closed its side, usually because
// it ended.
class [[nodiscard]] PipeReader : public io::Reader {
public:
    explicit PipeReader(sys::Handle handle) : handle_(handle) {}
    PipeReader(PipeReader&& other) : handle_(core::exchange(other.handle_, sys::Handle{-1})) {}
    PipeReader& operator=(PipeReader&& other) {
        core::swap(handle_, other.handle_);
        return *this;
    }
    ~PipeReader();

    Result<usize> read(Span<u8> buffer) override;
    sys::Handle handle() const { return handle_; }

private:
    sys::Handle handle_;
};

// Writes what a program reads. The program sees the end of its input when this is destroyed.
// Fails with "broken pipe" if the program does not read any more.
class [[nodiscard]] PipeWriter : public io::Writer {
public:
    explicit PipeWriter(sys::Handle handle) : handle_(handle) {}
    PipeWriter(PipeWriter&& other) : handle_(core::exchange(other.handle_, sys::Handle{-1})) {}
    PipeWriter& operator=(PipeWriter&& other) {
        core::swap(handle_, other.handle_);
        return *this;
    }
    ~PipeWriter();

    Result<usize> write(Span<const u8> data) override;
    sys::Handle handle() const { return handle_; }

private:
    sys::Handle handle_;
};

}  // namespace process
