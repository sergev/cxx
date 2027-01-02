// Where bytes come from and go to.
export module io:stream;

import core;
import fmt;
import sys;
import text;
import :error;

export namespace io {

using text::String;

// A source of bytes.
class Reader {
public:
    // Reads at most buffer.size() bytes and returns how many. 0 means that there are no more,
    // unless the buffer is empty. May return fewer than are still to come.
    virtual Result<usize> read(Span<u8> buffer) = 0;

    // Fills the whole buffer. Fails with "unexpected end" if there is not enough.
    Result<void> read_exact(Span<u8> buffer);
    // Reads everything up to the end, which must be UTF-8.
    Result<String> read_text();
    // Appends everything up to the end to a Vec<u8>. After an error it has what was read before.
    template <class Bytes>
        requires requires(Bytes& bytes, usize n) {
            bytes.resize(n, u8(0));
            { bytes.slice(n, n) } -> core::ConvertibleTo<Span<u8>>;
        }
    Result<void> read_all(Bytes& bytes) {
        for (;;) {
            usize size = bytes.size();
            bytes.resize(size + core::max(size, usize(8192)), u8(0));
            auto count = read(bytes.slice(size, bytes.size()));
            bytes.resize(size + (count ? *count : 0), u8(0));
            if (!count)
                return count.error();
            if (*count == 0)
                return {};
        }
    }

protected:
    ~Reader() = default;  // not virtual: nobody owns a Reader through this type
};

// A destination for bytes.
class Writer {
public:
    // Writes at least one byte, if there are any, and returns how many.
    virtual Result<usize> write(Span<const u8> data) = 0;
    // Passes on everything that is still in a buffer.
    virtual Result<void> flush();

    // Writes all of the data.
    Result<void> write_all(Span<const u8> data);
    Result<void> write_text(Str text) { return write_all(core::bytes_of(text)); }

    // Writes formatted text. See the package `fmt`.
    template <fmt::Formattable... Args>
    Result<void> print(fmt::Format<core::Identity<Args>...> format, const Args&... args) {
        PrintState state{*this, {}};
        fmt::write(
            {&state,
             [](void* target, Str text) {
                 auto& s = *static_cast<PrintState*>(target);
                 if (s.result)  // after an error, skip the rest
                     s.result = s.writer.write_text(text);
             }},
            format, args...);
        return state.result;
    }

protected:
    ~Writer() = default;

private:
    struct PrintState {
        Writer& writer;
        Result<void> result;
    };
};

// An open file of the system. Does not close it.
class HandleReader : public Reader {
public:
    constexpr explicit HandleReader(sys::Handle handle) : handle_(handle) {}
    Result<usize> read(Span<u8> buffer) override;

private:
    sys::Handle handle_;
};

class HandleWriter : public Writer {
public:
    constexpr explicit HandleWriter(sys::Handle handle) : handle_(handle) {}
    Result<usize> write(Span<const u8> data) override;

private:
    sys::Handle handle_;
};

// Reads from memory, which must outlive the reader.
class MemoryReader : public Reader {
public:
    explicit MemoryReader(Span<const u8> data) : rest_(data) {}
    explicit MemoryReader(Str text) : rest_(core::bytes_of(text)) {}
    Result<usize> read(Span<u8> buffer) override;

private:
    Span<const u8> rest_;
};

// Appends to a String, which must outlive the writer. All writes together must be UTF-8. A
// character can come in several pieces, and is appended when it is complete.
class StringWriter : public Writer {
public:
    explicit StringWriter(String& string) : string_(string) {}
    Result<usize> write(Span<const u8> data) override;
    // Fails if the last character is not complete, and forgets it.
    Result<void> flush() override;

private:
    String& string_;
    u8 begun_[4];  // a character that is not complete
    usize begun_size_ = 0;
};

}  // namespace io
