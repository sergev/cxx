module search;

import core;
import algo;
import collections;
import fmt;
import fs;
import io;
import sync;
import sys;
import text;
import thread;

namespace search {

static constexpr Str red = "\x1b[1;31m", purple = "\x1b[35m", green = "\x1b[32m", plain = "\x1b[0m";

static void append_colored(String& out, Str text, Str color_code, bool color) {
    if (color)
        out.append(color_code);
    out.append(text);
    if (color)
        out.append(plain);
}

Found search_text(Str content, Str name, const Pattern& pattern, const Options& options, bool color) {
    Found found;
    usize number = 0;
    for (Str line : text::lines(content)) {
        number++;
        auto match = pattern.find(line);
        if (bool(match) == options.invert)
            continue;
        found.lines++;
        if (options.names_only)
            break;
        if (options.count_only)
            continue;
        if (!name.is_empty()) {
            append_colored(found.output, name, purple, color);
            found.output.push(':');
        }
        if (options.show_numbers) {
            append_colored(found.output, fmt::format("{}", number), green, color);
            found.output.push(':');
        }
        if (color && match) {
            usize end = 0;
            while (match) {
                found.output.append(line.slice(end, match->start));
                append_colored(found.output, line.slice(match->start, match->end), red, true);
                end = match->end;
                // An empty match would be found again at the same place.
                usize next = end;
                if (match->start == match->end) {
                    if (end == line.size())
                        break;
                    next += text::decode(line.slice_from(end)).size;
                }
                match = pattern.find(line, next);
            }
            found.output.append(line.slice_from(end));
        } else {
            found.output.append(line);
        }
        found.output.push('\n');
    }
    if (options.names_only && found.lines > 0) {
        append_colored(found.output, name.is_empty() ? Str("(standard input)") : name, purple, color);
        found.output.push('\n');
    } else if (options.count_only) {
        if (!name.is_empty())
            found.output.append(fmt::format("{}:", name));
        found.output.append(fmt::format("{}\n", found.lines));
    }
    return found;
}

// The bytes as text, or nothing if they are something else.
static Option<Str> as_text(core::Span<const u8> bytes) {
    if (text::position_of_invalid(bytes) || algo::contains(bytes, u8(0)))
        return core::none;
    return Str(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

// Everything from a reader, which need not be text.
static io::Result<Vec<u8>> read_all(io::Reader& reader) {
    Vec<u8> result;
    for (;;) {
        usize size = result.size();
        result.resize(size + 64 * 1024, 0);
        auto count = reader.read(result.slice(size, result.size()));
        if (!count)
            return count.error();
        result.truncate(size + *count);
        if (*count == 0)
            return result;
    }
}

namespace {
struct Job {
    String path;
    Found found{};
    String problem{};
    bool is_done = false;
};
}  // namespace

static void add_files(Vec<Job>& jobs, Str path, const Options& options) {
    auto failed = [&](Str reason) {
        jobs.push({.path = String(path), .problem = String(reason), .is_done = true});
    };
    auto metadata = fs::metadata(path);
    if (!metadata)
        return failed(metadata.error().message());
    if (metadata->kind != fs::FileKind::directory) {
        jobs.push({.path = String(path)});
        return;
    }
    if (!options.recursive)
        return failed("it is a directory; use -r to search it");
    auto entries = fs::list(path);
    if (!entries)
        return failed(entries.error().message());
    for (const fs::Entry& entry : *entries) {
        String child = path == "." ? entry.name.clone() : fs::join(path, entry.name);
        if (entry.kind == fs::FileKind::directory)
            add_files(jobs, child, options);
        else if (entry.kind == fs::FileKind::file)
            jobs.push({.path = core::move(child)});
    }
}

static void run(Job& job, const Pattern& pattern, const Options& options, bool show_name, bool color) {
    bool is_input = job.path == "-";
    auto content = is_input ? read_all(io::stdin()) : fs::read_bytes(job.path);
    if (!content) {
        job.problem = String(content.error().message());
        return;
    }
    auto text = as_text(*content);
    if (!text)
        return;  // pictures, programs and so on
    Str name = !show_name ? Str() : is_input ? Str("(standard input)") : job.path.as_str();
    job.found = search_text(*text, options.names_only && !is_input ? job.path.as_str() : name, pattern,
                            options, color);
}

Outcome search_all(const Pattern& pattern, const Options& options) {
    Vec<Job> jobs;
    if (options.paths.is_empty() && options.recursive)
        add_files(jobs, ".", options);
    else if (options.paths.is_empty())
        jobs.push({.path = String("-")});
    for (const String& path : options.paths) {
        if (path == "-")
            jobs.push({.path = path.clone()});
        else
            add_files(jobs, path, options);
    }
    bool color = options.color.value_or(sys::is_terminal(sys::standard_output));
    bool show_name = options.recursive || options.paths.size() > 1;

    // The threads take the files in their order. Whoever finishes one tells the main thread, which
    // writes the results in the same order.
    Outcome outcome;
    sync::Atomic<usize> next;
    sync::Mutex<usize> finished;
    sync::Condition changed;
    usize count = core::min(options.threads ? options.threads : thread::processor_count(), jobs.size());
    Vec<thread::Thread<void>> threads;
    for (usize i = 0; i < count; i++) {
        threads.push(thread::spawn([&] {
            for (usize number; (number = next.add(1)) < jobs.size();) {
                Job& job = jobs[number];
                if (!job.is_done)
                    run(job, pattern, options, show_name, color);
                auto guard = finished.lock();
                job.is_done = true;
                ++*guard;
                changed.wake_one();
            }
        }));
    }
    for (Job& job : jobs) {
        {
            auto guard = finished.lock();
            changed.wait(guard, [&](usize) { return job.is_done; });
        }
        if (!job.problem.is_empty()) {
            (void)io::stdout().flush();
            io::eprintln("search: {}: {}", job.path, job.problem);
            outcome.errors++;
        }
        io::print("{}", job.found.output);
        outcome.lines += job.found.lines;
        job.found.output = String();
    }
    return outcome;
}

}  // namespace search
