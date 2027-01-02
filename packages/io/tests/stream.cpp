import core;
import io;
import sys;
import text;
import test;

using core::Span, core::Str, core::u8, core::usize;
using text::String;

namespace {

// Gives the data in pieces of a few bytes, as a slow connection would.
class SlowReader : public io::Reader {
public:
    SlowReader(Str text, usize step) : source_(text), step_(step) {}
    io::Result<usize> read(Span<u8> buffer) override {
        return source_.read(buffer.slice(0, core::min(buffer.size(), step_)));
    }

private:
    io::MemoryReader source_;
    usize step_;
};

// Fails with "timed out" every second time.
class TimedReader : public io::Reader {
public:
    TimedReader(Str text, usize step) : source_(text, step) {}
    io::Result<usize> read(Span<u8> buffer) override {
        late_ = !late_;
        if (late_)
            return io::Error(sys::Error(io::ErrorKind::timed_out));
        return source_.read(buffer);
    }

private:
    SlowReader source_;
    bool late_ = false;
};

// Remembers how often it was called. Fails when the limit is reached.
class CountingWriter : public io::Writer {
public:
    String text;
    int calls = 0;
    usize limit = 1000000;

    io::Result<usize> write(Span<const u8> data) override {
        calls++;
        if (text.size() >= limit)
            return io::Error(sys::Error(io::ErrorKind::no_space));
        usize size = core::min(data.size(), limit - text.size());
        text.append(Str(reinterpret_cast<const char*>(data.data()), size));
        return size;
    }
};

}  // namespace

static test::Case exact{"read_exact", [] {
    SlowReader reader("abcdef", 2);
    u8 buffer[5];
    test::check(bool(reader.read_exact(buffer)));
    test::equal(buffer[4], 'e');
    test::check(reader.read_exact(buffer).error().is_unexpected_end());
}};

static test::Case whole_text{"read_text", [] {
    Str text = "a\u00e9\u20ac\U0001f600z";
    for (usize step = 1; step < 8; step++) {
        SlowReader reader(text, step);
        test::equal(*reader.read_text(), text);
    }
    for (Str wrong : std::initializer_list<Str>{"ab\xff", "ab\xe2\x82", "\xff" "abcdefgh"}) {
        SlowReader reader(wrong, 1);
        test::check(reader.read_text().error().is_invalid_text());
    }
    // longer than the buffer, with characters across its end
    String large;
    while (large.size() < 50000)
        large.append("x\u20ac");
    io::MemoryReader reader(large.as_str());
    test::equal(reader.read_text()->size(), large.size());
}};

namespace {
// As much of a Vec<u8> as `read_all` needs. This package does not depend on `collections`.
struct Bytes {
    u8 data[30000];
    usize count = 0;
    usize size() const { return count; }
    void resize(usize size, u8 value) {
        for (; count < size; count++)
            data[count] = value;
        count = size;
    }
    Span<u8> slice(usize start, usize end) { return Span(data).slice(start, end); }
};
}  // namespace

static test::Case everything{"read_all", [] {
    Bytes bytes;
    bytes.resize(1, 'x');
    SlowReader reader("ab\xff", 2);
    test::check(bool(reader.read_all(bytes)));
    test::equal(bytes.size(), 4u);
    test::check(bytes.data[0] == 'x' && bytes.data[1] == 'a' && bytes.data[3] == 0xff);
}};

static test::Case reading_lines{"read_line", [] {
    for (usize step : {usize(1), usize(3), usize(100)}) {
        SlowReader source("one\n\ntw\u00f6\r\nlast", step);
        io::BufferedReader reader(source);
        String line;
        for (Str expected : std::initializer_list<Str>{"one", "", "tw\u00f6", "last"}) {
            test::check(*reader.read_line(line));
            test::equal(line, expected);
        }
        test::check(!*reader.read_line(line));
        test::check(line.is_empty());
    }
    String large;
    while (large.size() < 20000)
        large.append("0123456789");
    large.append("\nend\n");
    io::MemoryReader source(large.as_str());
    io::BufferedReader reader(source);
    String line;
    test::check(*reader.read_line(line));
    test::equal(line.size(), 20000u);
    u8 rest[10];
    test::equal(*reader.read(rest), 4u);  // what read_line left in the buffer
    test::equal(*reader.read(rest), 0u);

    io::MemoryReader wrong("ok\n\xff\n");
    io::BufferedReader wrong_reader(wrong);
    test::check(*wrong_reader.read_line(line));
    test::check(wrong_reader.read_line(line).error().is_invalid_text());
}};

static test::Case lines_after_errors{"read_line after an error", [] {
    String line;
    auto next = [&](io::BufferedReader& reader) -> String {
        for (;;) {
            auto more = reader.read_line(line);
            if (more)
                return *more ? line.clone() : String("the end");
            test::check(more.error().is(io::ErrorKind::timed_out));
            test::check(line.is_empty());
        }
    };
    for (usize step : {usize(1), usize(3), usize(100)}) {
        TimedReader source("one\n\ntw\u00f6\r\nlast", step);
        io::BufferedReader reader(source);
        for (Str expected : std::initializer_list<Str>{"one", "", "tw\u00f6", "last", "the end"})
            test::equal(next(reader), expected);
    }

    // `read` gets what has arrived of a line, too.
    TimedReader source("abcdef\ng\n", 4);
    io::BufferedReader reader(source);
    test::check(!reader.read_line(line));
    test::check(!reader.read_line(line));  // "abcd" is there
    u8 byte[1];
    test::equal(*reader.read(byte), 1u);
    test::equal(byte[0], 'a');
    test::equal(next(reader), "bcdef");
    test::equal(next(reader), "g");
}};

static test::Case long_lines{"read_line with a limit", [] {
    for (usize step : {usize(1), usize(3), usize(100)}) {
        SlowReader source("12345\r\n12345\n123456\nend\n123456", step);
        io::BufferedReader reader(source);
        String line;
        test::check(*reader.read_line(line, 5));
        test::equal(line, "12345");
        test::check(*reader.read_line(line, 5));
        for (int i = 0; i < 2; i++)
            test::check(reader.read_line(line, 5).error().is_too_long());
        test::check(*reader.read_line(line, 6));
        test::equal(line, "123456");
        test::check(*reader.read_line(line, 5));
        test::equal(line, "end");
        test::check(reader.read_line(line, 5).error().is_too_long());
        test::check(*reader.read_line(line));
        test::equal(line, "123456");
        test::check(!*reader.read_line(line, 0));
    }
    // Without an end, it stops soon.
    String large;
    while (large.size() < 100000)
        large.append("0123456789");
    io::MemoryReader source(large.as_str());
    io::BufferedReader reader(source);
    String line;
    test::check(reader.read_line(line, 10000).error().is_too_long());
    u8 rest[1];
    usize size = 0;
    while (*reader.read(rest) > 0)
        size++;
    test::equal(size, large.size());
}};

static test::Case buffering{"BufferedWriter", [] {
    using Mode = io::BufferedWriter::Mode;
    CountingWriter target;
    {
        io::BufferedWriter writer(target);
        for (int i = 0; i < 100; i++)
            *writer.write_text("ab\n");
        test::equal(target.calls, 0);
        *writer.flush();
        test::equal(target.calls, 1);
        *writer.write_text("end");
    }
    test::equal(target.text.size(), 303u);  // the destructor wrote the rest

    CountingWriter lines;
    io::BufferedWriter writer(lines, Mode::lines);
    *writer.write_text("a");
    test::equal(lines.calls, 0);
    *writer.write_text("b\nc");
    test::equal(lines.text, "ab\nc");
    writer.set_mode(Mode::direct);
    *writer.write_text("d");
    test::equal(lines.text, "ab\ncd");

    String large;
    while (large.size() < 20000)
        large.append("0123456789");
    CountingWriter big;
    io::BufferedWriter big_writer(big);
    *big_writer.write_text("<");
    *big_writer.write_text(large);
    *big_writer.write_text(">");
    *big_writer.flush();
    test::equal(big.text, text::concat("<", large, ">"));
}};

static test::Case write_errors{"errors while writing", [] {
    CountingWriter target;
    target.limit = 5;
    auto r = target.write_text("1234567");
    test::check(!r && r.error().is(io::ErrorKind::no_space));
    test::equal(target.text, "12345");
    test::equal(r.error().message(), "no space left");

    target.calls = 0;
    test::check(!target.print("{}{}{}", 1, 2, 3));
    test::equal(target.calls, 1);  // the rest was skipped

    io::BufferedWriter writer(target);
    test::check(bool(writer.write_text("x")));
    test::check(!writer.flush());
    test::check(bool(writer.flush()));  // the lost data does not stay in the way
}};

static test::Case printing{"print to a writer", [] {
    String s;
    io::StringWriter writer(s);
    *writer.print("{}-{}", 1, "x");
    test::equal(s, "1-x");
    test::check(writer.write_text("\xff").error().is_invalid_text());
    *writer.print("{}", io::Error::unexpected_end());
    test::equal(s, "1-xunexpected end of the data");
}};

static test::Case pieces{"characters in several pieces", [] {
    // Of 2, 3 and 4 bytes, with the first and last ones that are special.
    const Str text = "a\u00e9\u0800\ud7ff\uffff\U00010000\U0010ffffz";
    for (core::usize size = 1; size <= text.size(); size++) {
        String s;
        io::StringWriter writer(s);
        for (core::usize i = 0; i < text.size(); i += size)
            *writer.write_all(core::bytes_of(text).slice(i, core::min(i + size, text.size())));
        *writer.flush();
        test::equal(s, text);
    }
    for (Str wrong : std::initializer_list<Str>{"\xc3", "\xe0\xa0", "\xf0\x90\x80"}) {  // the rest never comes
        String s;
        io::StringWriter writer(s);
        *writer.write_text(wrong);
        test::equal(s, "");
        test::check(writer.flush().error().is_invalid_text());
        *writer.flush();  // it is forgotten
        *writer.write_text(wrong);
        test::check(writer.write_text("a").error().is_invalid_text());
    }
    for (Str wrong : std::initializer_list<Str>{"\x80", "\xc0", "\xe0\x80", "\xed\xa0", "\xf4\x90", "\xf5", "\xc3\xc3", "\xc3z"}) {
        String s;
        io::StringWriter writer(s);
        test::check(writer.write_text(wrong).error().is_invalid_text());
        test::equal(s, "");
    }
}};

static test::Case handles{"files of the system", [] {
    auto file = *sys::open("cxx.toml", sys::OpenMode::read);
    io::HandleReader reader(file);
    test::check(text::starts_with(*reader.read_text(), "[package]"));
    *sys::close(file);
    test::check(!reader.read_text());
}};

static test::Case output_lock{"OutputLock", [] {
    static core::u32 stage = 0;
    sys::Thread thread;
    {
        io::OutputLock lock, again;  // the same thread may have several
        io::print("");
        thread = *sys::start_thread([](void*) {
            io::OutputLock other;
            __atomic_store_n(&stage, 1, __ATOMIC_RELEASE);
        }, nullptr);
        sys::sleep(20'000'000);
        test::equal(__atomic_load_n(&stage, __ATOMIC_ACQUIRE), 0u);
    }
    sys::join_thread(thread);
    test::equal(stage, 1u);
}};
