// What a client does without a real server. tests/interop.py has the tests with one.
import core;
import collections;
import io;
import random;
import sys;
import test;
import text;
import thread;
import tls;
import x509;

using collections::Vec;
using core::Span, core::Str, core::u8, core::usize;
using tls::Client, tls::ErrorKind;

namespace {

// Keeps what is written.
class Recorder : public io::Writer {
public:
    io::Result<usize> write(Span<const u8> data) override {
        if (is_broken)
            return io::Error(sys::Error(io::ErrorKind::connection_reset));
        written.append(data);
        return data.size();
    }
    io::Result<void> flush() override {
        flushed = written.size();
        return {};
    }
    Vec<u8> written;
    usize flushed = 0;
    bool is_broken = false;
};

}  // namespace

static tls::Error connect(Span<const u8> answer, Recorder& recorder, Str host = "example.com") {
    io::MemoryReader reader(answer);
    x509::Roots roots;
    auto client = Client::connect(reader, recorder, host, {.roots = roots});
    test::check(!client);
    return client ? tls::Error(ErrorKind::protocol, "") : client.error();
}

static bool contains(Span<const u8> data, Str part) {
    for (usize i = 0; i + part.size() <= data.size(); i++)
        if (data.slice(i, i + part.size()) == core::bytes_of(part))
            return true;
    return false;
}

static test::Case hello{"first message", [] {
    Recorder recorder;
    test::check(connect({}, recorder).kind == ErrorKind::connection_lost);
    const auto& data = recorder.written;
    test::equal(data[0], 22);
    test::equal((usize(data[3]) << 8 | data[4]) + 5, data.size());
    test::equal(data[5], 1);
    test::check(contains(data, "example.com"));
    test::equal(recorder.flushed, data.size());

    // An address is not a name, and a name has no point at the end.
    Recorder second;
    connect({}, second, "192.0.2.1");
    test::check(!contains(second.written, "192.0.2.1"));
    Recorder third;
    connect({}, third, "example.com.");
    test::check(contains(third.written, "example.com") && !contains(third.written, "example.com."));
    // Nothing is used twice.
    test::check(!(data.slice(11, 43) == third.written.slice(11, 43)));
}};

static test::Case errors{"errors", [] {
    Recorder recorder;
    const u8 alert[] = {21, 3, 3, 0, 2, 2, 40};
    auto error = connect(alert, recorder);
    test::check(error.kind == ErrorKind::refused);
    test::check(text::contains(error.message(), "nothing that both sides support"));
    test::check(error.to_io().is_invalid_data());

    test::check(connect(core::bytes_of("HTTP/1.1 400 Bad Request\r\n\r\n"), recorder).kind ==
                ErrorKind::protocol);
    // The server learns about it.
    const auto& data = recorder.written;
    test::equal(data[data.size() - 7], 21);
    test::equal(data[data.size() - 2], 2);

    Recorder broken;
    broken.is_broken = true;
    error = connect({}, broken);
    test::check(error.kind == ErrorKind::connection);
    test::check(error.to_io().is(io::ErrorKind::connection_reset));
    test::equal(error.message(), "connection reset");

    text::String host;
    for (int i = 0; i < 70000; i++)
        host.push('a');
    test::check(connect({}, recorder, host).kind == ErrorKind::certificate);
}};

// Random records that look right from the outside
static test::Case garbage{"random answers", [] {
    random::Generator generator(1);
    Vec<Vec<u8>> answers;
    for (int i = 0; i < 2000; i++) {
        Vec<u8> answer;
        for (usize records = generator.below(4) + 1; records > 0; records--) {
            usize size = generator.below(200);
            for (usize byte : {usize(20 + generator.below(4)), usize(3), usize(3), usize(0), size})
                answer.push(static_cast<u8>(byte));
            usize start = answer.size();
            for (usize k = 0; k < size; k++)
                answer.push(static_cast<u8>(generator.below(256)));
            if (size > 6 && answer[start - 5] == 22) {  // the start of a ServerHello
                const u8 header[] = {2, 0, 0, static_cast<u8>(size - 4), 3, 3};
                for (usize k = 0; k < 6; k++)
                    answer[start + k] = header[k];
            }
        }
        answers.push(core::move(answer));
    }
    // Without optimization this takes seconds.
    constexpr usize threads = 4;
    thread::parallel(threads, [&](usize first) {
        for (usize i = first; i < answers.size(); i += threads) {
            Recorder recorder;
            connect(answers[i], recorder);
        }
    });
}};
