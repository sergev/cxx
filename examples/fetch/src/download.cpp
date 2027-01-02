module fetch;

import core;
import alloc;
import collections;
import crypto;
import fmt;
import fs;
import http;
import io;
import process;
import sync;
import sys;
import text;
import thread;
import time;

namespace fetch {

namespace {

enum class State : u8 { waiting, active, done, failed };

// What the threads tell the one that shows the progress.
struct Progress {
    sync::Atomic<State> state;
    sync::Atomic<u64> bytes;
};

// Writes to a file, and calculates its checksum at the same time.
class CheckedFile : public io::Writer {
public:
    CheckedFile(fs::File& file, sync::Atomic<u64>& bytes) : file_(file), bytes_(bytes) {}

    io::Result<usize> write(Span<const u8> data) override {
        auto count = file_.write(data);
        if (count) {
            hasher_.add(data.slice(0, *count));
            bytes_.add(*count);
        }
        return count;
    }
    String checksum() const { return text::to_hex(hasher_.finish().bytes()); }

private:
    fs::File& file_;
    sync::Atomic<u64>& bytes_;
    crypto::Hasher hasher_;
};

struct Failure {
    String message;
    bool is_temporary = false;
};

// What the threads tell about a file when they are done with it.
struct Report {
    usize job;
    core::Result<u64, Failure> result;  // its size
};

}  // namespace

static core::Result<u64, Failure> try_once(http::Client& client, const Job& job, Str target,
                                           Progress& progress) {
    auto cannot_write = [&](const io::Error& error) {
        return Failure{fmt::format("cannot write '{}': {}", target, error)};
    };
    Str directory = fs::parent(target).value_or(".");
    if (auto r = fs::make_directories(directory); !r)
        return cannot_write(r.error());
    auto temporary = fs::TemporaryFile::create_in(directory);
    if (!temporary)
        return cannot_write(temporary.error());

    progress.bytes.store(0);
    CheckedFile output(temporary->file(), progress.bytes);
    auto response = client.get(job.address, output);
    if (!response) {
        using http::ErrorKind;
        auto kind = response.error().kind;
        bool is_temporary = kind == ErrorKind::no_connection || kind == ErrorKind::connection_lost ||
                            kind == ErrorKind::timed_out;
        return Failure{core::move(response.error().description), is_temporary};
    }
    if (response->status != 200) {
        bool is_temporary = response->status >= 500 || response->status == 429;
        return Failure{fmt::format("the server answered with status {}", response->status), is_temporary};
    }
    if (!job.checksum.is_empty() && output.checksum() != job.checksum)
        return Failure{fmt::format("the checksum is {}", output.checksum())};
    if (auto r = temporary->keep_as(target); !r)
        return cannot_write(r.error());
    return response->size;
}

static void show(const Options& options, const Vec<alloc::Box<Progress>>& all, time::Instant start, usize& drawn) {
    u64 bytes = 0;
    usize done = 0;
    String lines;
    // Lines that do not fit would spoil the display: the cursor could not go back to its start.
    auto terminal = io::terminal_size().value_or({.columns = 80, .rows = 24});
    usize width = static_cast<usize>(core::max(terminal.columns - 15, 1));
    usize space = static_cast<usize>(core::max(terminal.rows - 2, 0));
    for (usize i = 0; i < all.size(); i++) {
        State state = all[i]->state.load();
        u64 count = all[i]->bytes.load();
        bytes += count;
        done += state == State::done || state == State::failed;
        if (state == State::active && space > 0) {
            space--;
            lines.append(fmt::format("\x1b[K  {:>10}  {}\n", format_size(count),
                                     shorten(options.jobs[i].file, width)));
        }
    }
    auto seconds = start.elapsed().to_seconds_f64();
    auto speed = static_cast<u64>(static_cast<core::f64>(bytes) / core::max(seconds, 0.001));
    String up = drawn ? fmt::format("\x1b[{}A", drawn) : String();
    io::eprint("{}\x1b[J{} of {} files, {}, {}/s\n{}", up, done, all.size(), format_size(bytes),
               format_size(speed), lines);
    drawn = 1;
    for (char c : lines.as_str())
        drawn += c == '\n';
}

// Tries several times, if that can help.
static core::Result<u64, Failure> get(http::Client& client, const Job& job, const Options& options,
                                      Progress& progress, const sync::Atomic<bool>& stop) {
    String target = fs::join(options.directory, job.file);
    if (!options.replace && fs::exists(target))
        return Failure{fmt::format("'{}' exists; use -f to replace it", target)};
    for (usize attempt = 1;; attempt++) {
        auto result = try_once(client, job, target, progress);
        if (result || !result.error().is_temporary || attempt == options.attempts)
            return result;
        for (usize i = 0; i < 5 * attempt * attempt; i++) {
            if (stop.load())
                return result;
            time::sleep(time::milliseconds(100));
        }
    }
}

Summary download_all(const Options& options, Option<process::Signals> signals) {
    // An Atomic cannot move, so a Vec cannot contain it directly.
    Vec<alloc::Box<Progress>> progress;
    for (usize i = 0; i < options.jobs.size(); i++)
        progress.push(alloc::Box<Progress>::make());

    sync::Channel<Report> reports;
    sync::Atomic<bool> stop;
    auto downloads = thread::spawn([&] {
        sync::Atomic<usize> next;
        thread::parallel(core::min(options.threads, options.jobs.size()), [&](usize) {
            // Each thread keeps its connections for the next file.
            http::Client client({.size_limit = options.limit, .stop = &stop});
            for (usize i; !stop.load() && (i = next.add(1)) < options.jobs.size();) {
                progress[i]->state.store(State::active);
                auto result = get(client, options.jobs[i], options, *progress[i], stop);
                if (!result && stop.load())
                    break;
                progress[i]->state.store(result ? State::done : State::failed);
                reports.send({i, core::move(result)});
            }
        });
        reports.close();
    });

    Summary summary;
    bool is_terminal = !options.quiet && sys::is_terminal(sys::standard_error);
    auto start = time::Instant::now();
    usize drawn = 0;
    while (!reports.is_finished()) {
        if (signals && !summary.stopped_by) {
            summary.stopped_by = signals->try_wait();
            if (summary.stopped_by) {
                stop.store(true);
                signals = core::none;
            }
        }
        if (auto report = reports.receive_for(time::milliseconds(100))) {
            if (drawn)
                io::eprint("\x1b[{}A\x1b[J", core::exchange(drawn, 0));
            const Job& job = options.jobs[report->job];
            if (auto& result = report->result) {
                summary.files++;
                summary.bytes += *result;
                if (!options.quiet)
                    io::eprintln("{}  {}", fs::join(options.directory, job.file), format_size(*result));
            } else {
                summary.failures++;
                io::eprintln("error: {}: {}", job.address, result.error().message);
            }
        }
        if (is_terminal && !reports.is_closed())
            show(options, progress, start, drawn);
    }
    if (drawn)
        io::eprint("\x1b[{}A\x1b[J", drawn);
    return summary;
}

}  // namespace fetch
