module search;

import core;
import algo;
import collections;
import fmt;
import fs;
import io;
import regex;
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

Found search_text(Str content, Str name, const Regex& pattern, const Options& options, bool color) {
    Found found;
    usize number = 0;
    for (Str line : text::lines(content)) {
        number++;
        const bool match = pattern.is_match(line);
        if (match == options.invert)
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
            for (const regex::Match& part : pattern.find_all(line)) {
                if (part.text.is_empty())
                    continue;
                found.output.append(line.slice(end, part.position));
                append_colored(found.output, part.text, red, true);
                end = part.end();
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

// The contents of a file, or of standard input. They need not be text.
static io::Result<Vec<u8>> read(Str path) {
    if (path != "-")
        return fs::read_bytes(path);
    Vec<u8> content;
    if (auto r = io::stdin().read_all(content); !r)
        return r.error();
    return content;
}

namespace {
struct Job {
    String path;
    Found found{};
    String problem{};
};
}  // namespace

static void add_files(Vec<Job>& jobs, Str path, const Options& options) {
    auto failed = [&](Str reason) {
        jobs.push({.path = String(path), .problem = String(reason)});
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

static void run(Job& job, const Regex& pattern, const Options& options, bool show_name, bool color) {
    bool is_input = job.path == "-";
    auto content = read(job.path);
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

Outcome search_all(const Regex& pattern, const Options& options) {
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

    // The threads take the files in their order, and this one writes the results in the same order.
    Outcome outcome;
    thread::Pool pool(options.threads ? options.threads : thread::processor_count());
    Vec<thread::Task<void>> tasks;
    for (Job& job : jobs)
        tasks.push(pool.spawn([&] {
            if (job.problem.is_empty())
                run(job, pattern, options, show_name, color);
        }));
    for (auto [i, job] : algo::enumerate(jobs)) {
        tasks[i].join();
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
