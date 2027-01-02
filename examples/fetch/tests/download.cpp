import core;
import fetch;
import fmt;
import fs;
import io;
import net;
import process;
import sync;
import sys;
import test;
import text;
import thread;
import time;

using core::Str;
using text::String;

namespace {
// Answers requests until the program connects to /stop.
struct Server {
    net::TcpListener listener = *net::TcpListener::bind({net::IpAddress::local_v4(), 0});
    sync::Atomic<core::u32> requests;
    thread::Thread<void> thread = thread::spawn([this] { run(); });

    ~Server() {
        auto last = net::TcpStream::connect(*listener.local_address());
        if (last)
            (void)last->write_text("GET /stop HTTP/1.1\r\n\r\n");
        thread.join();
    }
    String address(Str path) const {
        return fmt::format("http://{}{}", *listener.local_address(), path);
    }
    void run() {
        for (;;) {
            auto client = listener.accept();
            if (!client)
                return;
            client->set_timeout(time::seconds(5));
            io::BufferedReader reader(*client);
            String request, line;
            if (!reader.read_line(request).value_or(false))
                continue;
            if (text::contains(request, "/stop"))
                return;
            while (reader.read_line(line).value_or(false) && !line.is_empty()) {
            }
            if (text::contains(request, "/silent")) {
                // Now the program would wait for a long time.
                *sys::stop({sys::process_id()}, sys::StopRequest::ask);
                (void)reader.read_line(line);
                continue;
            }
            bool is_first = requests.add(1) == 0;
            Str status = "200 OK", body = "hello";
            if (text::contains(request, "/missing"))
                status = "404 Not Found";
            if (text::contains(request, "/busy") && is_first)
                status = "503 Busy";
            (void)client->print("HTTP/1.1 {}\r\nContent-Length: {}\r\nConnection: close\r\n\r\n{}", status,
                                text::contains(request, "/cut") ? 9 : 5, body);
        }
    }
};
}  // namespace

static constexpr Str hello = "2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824";

static fetch::Options options_for(const fs::TemporaryDirectory& directory, String address, Str checksum = "") {
    fetch::Options options;
    options.directory = String(directory.path());
    options.quiet = true;
    options.attempts = 2;
    options.jobs.push({core::move(address), String("file"), String(checksum)});
    return options;
}

static test::Case good{"a good file", [] {
    Server server;
    auto directory = *fs::TemporaryDirectory::create();
    auto summary = fetch::download_all(options_for(directory, server.address("/x"), hello));
    test::equal(summary.files, 1u);
    test::equal(summary.bytes, 5u);
    test::equal(*fs::read_text(directory.join("file")), "hello");
    // It is there now.
    test::equal(fetch::download_all(options_for(directory, server.address("/x"))).failures, 1u);
    test::equal(server.requests.load(), 1u);
}};

static test::Case again{"tries again", [] {
    Server server;
    auto directory = *fs::TemporaryDirectory::create();
    test::equal(fetch::download_all(options_for(directory, server.address("/busy"))).files, 1u);
    test::equal(server.requests.load(), 2u);
}};

static test::Case bad{"nothing is left after an error", [] {
    Server server;
    auto directory = *fs::TemporaryDirectory::create();
    String wrong(hello);
    wrong.truncate(63);
    wrong.push('0');
    test::equal(fetch::download_all(options_for(directory, server.address("/x"), wrong)).failures, 1u);
    test::equal(fetch::download_all(options_for(directory, server.address("/missing"))).failures, 1u);
    test::equal(fetch::download_all(options_for(directory, server.address("/cut"))).failures, 1u);
    test::equal(fs::list(directory.path())->size(), 0u);
    test::equal(server.requests.load(), 4u);
}};

static test::Case stopped{"a signal ends it", [] {
    Server server;
    auto directory = *fs::TemporaryDirectory::create();
    auto options = options_for(directory, server.address("/silent"));
    options.threads = 1;
    options.jobs.push({server.address("/x"), String("next"), String()});
    auto signals = *process::Signals::create({process::Signal::terminate});
    auto start = time::Instant::now();
    auto summary = fetch::download_all(options, core::move(signals));
    test::check(summary.stopped_by == process::Signal::terminate);
    test::check(start.elapsed() < time::seconds(4));
    test::equal(summary.files + summary.failures, 0u);
    test::equal(fs::list(directory.path())->size(), 0u);
}};
