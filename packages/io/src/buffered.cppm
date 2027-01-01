// Fewer and larger requests to the system.
export module io:buffered;

import core;
import text;
import :error;
import :stream;

export namespace io {

// Reads larger pieces from another reader, which must outlive this one.
class BufferedReader : public Reader {
public:
    explicit BufferedReader(Reader& source) : source_(source) {}
    BufferedReader(const BufferedReader&) = delete;

    Result<usize> read(Span<u8> buffer) override;

    // Reads a line, which replaces the contents of `line`. The end of the line, "\n" or
    // "\r\n", is not included. Returns false if there are no more lines.
    //
    // If reading fails, for example with "timed out", the part of the line that has arrived is kept,
    // and the next call goes on with it. A line that is not UTF-8 is skipped.
    //
    // Fails with "too long" if the line has more than `limit` bytes. It is kept too, so a higher limit
    // can still get it. Always use a limit for what comes from strangers: a line without an end would
    // fill the memory.
    Result<bool> read_line(String& line, usize limit = core::max_of<usize>);

private:
    // The bytes that are read but not used yet. Gets more if there are none.
    Result<Span<const u8>> fill();

    Reader& source_;
    usize start_ = 0, end_ = 0;
    u8 buffer_[8192];
    // The start of a line that has not arrived completely, and how much of it `read` has taken. It
    // comes before what is in the buffer.
    String partial_;
    usize taken_ = 0;
};

// Collects data for another writer, which must outlive this one.
//
// The destructor writes what is left, but cannot report an error. Call `flush()` before, if
// it matters.
class BufferedWriter : public Writer {
public:
    enum class Mode : u8 {
        blocks,  // writes when the buffer is full
        lines,   // also writes after the end of a line
        direct,  // does not keep anything
    };

    explicit BufferedWriter(Writer& target, Mode mode = Mode::blocks)
        : target_(target), mode_(mode) {}
    BufferedWriter(const BufferedWriter&) = delete;
    ~BufferedWriter() { (void)flush(); }

    Result<usize> write(Span<const u8> data) override;
    Result<void> flush() override;
    void set_mode(Mode mode) { mode_ = mode; }

private:
    Writer& target_;
    Mode mode_;
    usize size_ = 0;
    u8 buffer_[8192];
};

}  // namespace io
