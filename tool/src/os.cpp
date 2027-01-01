module cxx;

import core;
import algo;
import collections;
import fmt;
import fs;
import io;
import process;
import sys;
import text;

namespace cxx::os {

static Error failure(Str action, Str path, const io::Error& reason) {
    return fmt::format("cannot {} '{}': {}", action, path, reason);
}

// Passes on the result of a function of `fs`.
template <class T>
static Result<T> explain(io::Result<T>&& result, Str action, Str path) {
    if (!result)
        return failure(action, path, result.error());
    if constexpr (core::Void<T>)
        return {};
    else
        return *core::move(result);
}

bool is_executable(Str path) {
    auto data = fs::metadata(path);
    return data && data->executable && data->kind != fs::FileKind::directory;
}

Result<String> read_text(Str path) { return explain(fs::read_text(path), "read", path); }
Result<Vec<u8>> read_bytes(Str path) { return explain(fs::read_bytes(path), "read", path); }
Result<void> write_file(Str path, Str text) {
    return explain(fs::replace_text(path, text), "write", path);
}
Result<void> write_file(Str path, Span<const u8> data) {
    return explain(fs::replace_bytes(path, data), "write", path);
}

Result<void> remove_file(Str path) {
    auto r = fs::remove_file(path);
    if (!r && r.error().is(io::ErrorKind::not_found))
        return {};
    return explain(core::move(r), "remove", path);
}

static Result<void> list_into(Vec<String>& files, Str directory, Str prefix) {
    auto entries = list_directory(directory);
    if (!entries)
        return entries.error();
    for (const fs::Entry& entry : *entries) {
        if (text::starts_with(entry.name, "."))
            continue;
        String full = fs::join(directory, entry.name), shown = fs::join(prefix, entry.name);
        // A link to a directory counts as one.
        if (!fs::is_directory(full))
            files.push(core::move(shown));
        else if (auto r = list_into(files, full, shown); !r)
            return r;
    }
    return {};
}

Result<Vec<String>> list_files(Str directory) {
    Vec<String> files;
    if (auto r = list_into(files, directory, ""); !r)
        return r.error();
    algo::sort(files);
    return files;
}

Result<Vec<fs::Entry>> list_directory(Str directory) {
    return explain(fs::list(directory), "read directory", directory);
}
Result<void> remove_tree(Str directory) {
    return explain(fs::remove_tree(directory), "remove", directory);
}
Result<void> rename(Str from, Str to) { return explain(fs::rename(from, to), "create", to); }
Result<void> make_directories(Str path) {
    return explain(fs::make_directories(path), "create directory", path);
}
Result<void> make_new_directory(Str path) {
    return explain(fs::make_directory(path), "create directory", path);
}
Result<String> real_path(Str path) { return explain(fs::real_path(path), "open", path); }

Result<fs::File> lock_file(Str path) {
    auto file = fs::File::append(path);
    if (!file)
        return failure("open", path, file.error());
    if (auto r = file->lock(); !r)
        return failure("lock", path, r.error());
    return *core::move(file);
}

static process::Command command(Str program, const Vec<String>& arguments, Str directory) {
    process::Command result(program);
    result.arguments(arguments);
    // PWD would be wrong in another directory, and some programs trust it, such as Clang.
    if (!directory.is_empty())
        result.directory(directory).remove_variable("PWD");
    return result;
}

Result<Output> capture(Str program, const Vec<String>& arguments, Str directory) {
    auto result = command(program, arguments, directory).capture();
    if (!result)
        return failure("run", program, result.error());
    return Output{result->status.shell_code(), String::from_utf8_lossy(result->output),
                  String::from_utf8_lossy(result->error)};
}

static Result<String> read_pipe(Option<process::PipeReader>& pipe, Str program) {
    Vec<u8> data;
    u8 buffer[1024];
    for (;;) {
        auto size = pipe->read(buffer);
        if (!size)
            return failure("run", program, size.error());
        if (*size == 0)
            return String::from_utf8_lossy(data);
        data.append(Span<const u8>(buffer, *size));
    }
}

Result<Vec<Output>> capture_all(Str program, const Vec<Vec<String>>& arguments, usize at_once) {
    Vec<Output> outputs;
    Deque<process::Child> running;
    Option<Error> problem;
    usize next = 0;
    // Waits for all that were started, even after a problem.
    while (!running.is_empty() || (next < arguments.size() && !problem)) {
        if (running.size() < at_once && next < arguments.size() && !problem) {
            auto child = command(program, arguments[next++], "")
                             .input(process::Stream::none())
                             .output(process::Stream::pipe())
                             .error(process::Stream::pipe())
                             .start();
            if (child)
                running.push_back(*core::move(child));
            else
                problem = failure("run", program, child.error());
            continue;
        }
        process::Child child = *running.pop_front();
        auto out = read_pipe(child.output, program), err = read_pipe(child.error, program);
        auto status = child.wait();
        if (!out || !err)
            problem = !out ? out.error() : err.error();
        else if (!status)
            problem = failure("run", program, status.error());
        else
            outputs.push({status->shell_code(), *core::move(out), *core::move(err)});
    }
    if (problem)
        return *core::move(problem);
    return outputs;
}

Result<i32> run(Str program, const Vec<String>& arguments, Str directory, Stdout out) {
    auto c = command(program, arguments, directory);
    if (out == Stdout::to_stderr)
        c.output(process::Stream::to(sys::standard_error));
    auto status = c.run();
    if (!status)
        return failure("run", program, status.error());
    return status->shell_code();
}

Error replace(Str program, const Vec<String>& arguments) {
    return failure("run", program, command(program, arguments, "").replace());
}

}  // namespace cxx::os
