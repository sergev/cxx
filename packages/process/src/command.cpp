module process;

import core;
import collections;
import env;
import io;
import sys;
import text;

namespace process {

// Pipes

static void close_pipe(sys::Handle handle) {
    if (handle.number != -1)
        (void)sys::close(handle);
}

PipeReader::~PipeReader() { close_pipe(handle_); }
PipeWriter::~PipeWriter() { close_pipe(handle_); }

Result<usize> PipeReader::read(Span<u8> buffer) {
    auto count = sys::read(handle_, buffer);
    if (!count)
        return io::Error(count.error());
    return *count;
}

Result<usize> PipeWriter::write(Span<const u8> data) {
    auto count = sys::write_to_pipe(handle_, data);
    if (!count)
        return io::Error(count.error());
    return *count;
}

// Child

Result<Status> Child::wait() {
    input.reset();
    if (!status_) {
        auto status = sys::wait_for(process_);
        if (!status)
            return io::Error(status.error());
        status_ = Status(*status);
    }
    return *status_;
}

Result<Option<Status>> Child::try_wait() {
    if (!status_) {
        auto status = sys::try_wait_for(process_);
        if (!status)
            return io::Error(status.error());
        if (!*status)
            return Option<Status>();
        status_ = Status(**status);
    }
    return Option<Status>(*status_);
}

Result<void> Child::stop(sys::StopRequest how) {
    // After its end, the number may belong to another program.
    auto status = try_wait();
    if (!status)
        return status.error();
    if (*status)
        return {};
    if (auto r = sys::stop(process_, how); !r)
        return io::Error(r.error());
    return {};
}

static Result<String> as_text(const Vec<u8>& bytes) {
    auto text = String::from_utf8(bytes);
    if (!text)
        return io::Error::invalid_text();
    return *core::move(text);
}

Result<String> Output::output_text() const { return as_text(output); }
Result<String> Output::error_text() const { return as_text(error); }

// Command

Command& Command::directory(Str path) {
    directory_ = String(path);
    return *this;
}

Command& Command::variable(Str name, Str value) {
    variables_.insert(String(name), String(value));
    return *this;
}

Command& Command::remove_variable(Str name) {
    variables_.insert(String(name), core::none);
    return *this;
}

Command& Command::clear_variables() {
    clear_variables_ = true;
    variables_.clear();
    return *this;
}

Command& Command::input(Stream stream) {
    core::check(stream.kind_ != Stream::Kind::output, "only for the error stream");
    input_ = stream;
    return *this;
}

Command& Command::output(Stream stream) {
    core::check(stream.kind_ != Stream::Kind::output, "only for the error stream");
    output_ = stream;
    return *this;
}

Command& Command::error(Stream stream) {
    error_ = stream;
    return *this;
}

// Texts with a zero byte at the end, and a list of pointers to them.
struct ZeroTerminated {
    Vec<String> texts;
    Vec<const char*> pointers;
    bool valid = true;

    void add(String text) {
        valid = valid && !text::contains(text, "\0");
        text.push('\0');
        pointers.push(text.as_str().data());  // moving the String does not move its text
        texts.push(core::move(text));
    }
    void finish() { pointers.push(nullptr); }
};

// Everything that must exist while a program is started.
struct Command::Prepared {
    ZeroTerminated names, arguments, variables;
    sys::ProgramRequest request{};
    // The sides of the pipes for this program.
    Option<PipeWriter> input;
    Option<PipeReader> output, error;
    // What to close after the start: the other sides, and files that lead nowhere.
    Vec<PipeReader> opened;
};

Result<void> Command::prepare(Prepared& result) const {
    String program = program_.clone();
    if (!text::contains(program, "/")) {
        auto path = find_program(program);
        if (!path)
            return io::Error(sys::Error(io::ErrorKind::not_found));
        program = *core::move(path);
    }
    result.names.add(core::move(program));
    result.request.program = result.names.pointers[0];
    if (directory_) {
        result.names.add(directory_->clone());
        result.request.directory = result.names.pointers[1];
    }

    result.arguments.add(program_.clone());
    for (const String& argument : arguments_)
        result.arguments.add(argument.clone());
    result.arguments.finish();
    result.request.arguments = result.arguments.pointers.data();

    if (clear_variables_ || !variables_.is_empty()) {
        if (!clear_variables_)
            for (auto [name, value] : env::variables())
                if (!variables_.contains(name))
                    result.variables.add(text::concat(name, "=", value));
        for (auto [name, value] : variables_)
            if (value)
                result.variables.add(text::concat(name, "=", *value));
        result.variables.finish();
        result.request.environment = result.variables.pointers.data();
    }
    if (!result.names.valid || !result.arguments.valid || !result.variables.valid)
        return io::Error(sys::Error(io::ErrorKind::invalid_input));

    // Returns the file for the new program.
    auto open = [&](Stream stream, sys::Handle standard, auto& own_side) -> Result<sys::Handle> {
        switch (stream.kind_) {
        case Stream::Kind::inherit: return standard;
        case Stream::Kind::file: return stream.file_;
        case Stream::Kind::output: return result.request.output;
        case Stream::Kind::none: {
            auto file = sys::open("/dev/null", sys::OpenMode::update);
            if (!file)
                return io::Error(file.error());
            result.opened.emplace(*file);
            return *file;
        }
        case Stream::Kind::pipe: {
            auto pipe = sys::make_pipe();
            if (!pipe)
                return io::Error(pipe.error());
            bool is_input = standard == sys::standard_input;
            own_side.emplace(is_input ? pipe->write_end : pipe->read_end);
            sys::Handle other = is_input ? pipe->read_end : pipe->write_end;
            result.opened.emplace(other);
            return other;
        }
        }
        return standard;
    };
    auto input = open(input_, sys::standard_input, result.input);
    if (!input)
        return input.error();
    result.request.input = *input;
    auto output = open(output_, sys::standard_output, result.output);
    if (!output)
        return output.error();
    result.request.output = *output;
    auto error = open(error_, sys::standard_error, result.error);
    if (!error)
        return error.error();
    result.request.error = *error;
    return {};
}

Result<Child> Command::start() {
    Prepared prepared;
    if (auto r = prepare(prepared); !r)
        return r.error();
    // What was printed before should also appear before the output of the program.
    {
        io::OutputLock lock;
        (void)io::stdout().flush();
    }
    auto process = sys::start_program(prepared.request);
    if (!process)
        return io::Error(process.error());
    Child child(*process);
    child.input = core::move(prepared.input);
    child.output = core::move(prepared.output);
    child.error = core::move(prepared.error);
    return child;
}

Result<Status> Command::run() {
    auto child = start();
    if (!child)
        return child.error();
    child->output.reset();
    child->error.reset();
    return child->wait();
}

// Reads what is there. Drops the pipe at its end.
static Result<void> collect(Option<PipeReader>& pipe, Vec<u8>& data) {
    u8 buffer[16384];
    auto count = pipe->read(buffer);
    if (!count)
        return count.error();
    if (*count == 0)
        pipe.reset();
    data.append(Span(buffer).slice(0, *count));
    return {};
}

static Result<void> exchange(Child& child, Str text, Vec<u8>& output, Vec<u8>& error) {
    // The program may wait for us to read while it does not read itself, so never write more
    // than the pipe can hold.
    Span rest = core::bytes_of(text);
    if (rest.is_empty())
        child.input.reset();
    else if (auto r = sys::set_nonblocking(child.input->handle(), true); !r)
        return io::Error(r.error());
    constexpr sys::Handle no_file{-1};
    while (child.input || child.output || child.error) {
        sys::PollItem items[] = {
            {child.input ? child.input->handle() : no_file, false, true},
            {child.output ? child.output->handle() : no_file, true, false},
            {child.error ? child.error->handle() : no_file, true, false},
        };
        if (auto r = sys::poll(items); !r)
            return io::Error(r.error());
        if (items[0].can_write) {
            auto count = child.input->write(rest);
            if (count)
                rest = rest.slice_from(*count);
            else if (count.error().is(io::ErrorKind::broken_pipe))
                rest = {};  // the program does not want to know the rest
            else if (!count.error().is(io::ErrorKind::would_block))
                return count.error();
            if (rest.is_empty())
                child.input.reset();
        }
        if (items[1].can_read)
            if (auto r = collect(child.output, output); !r)
                return r;
        if (items[2].can_read)
            if (auto r = collect(child.error, error); !r)
                return r;
    }
    return {};
}

Result<Output> Command::capture(Str text) {
    Stream old_input = input_, old_output = output_, old_error = error_;
    input_ = Stream::pipe();
    output_ = Stream::pipe();
    if (error_.kind_ != Stream::Kind::output)
        error_ = Stream::pipe();
    auto child = start();
    input_ = old_input;
    output_ = old_output;
    error_ = old_error;
    if (!child)
        return child.error();
    Vec<u8> output, error;
    auto exchanged = exchange(*child, text, output, error);
    if (!exchanged)
        (void)child->kill();
    auto status = child->wait();
    if (!exchanged)
        return exchanged.error();
    if (!status)
        return status.error();
    return Output{*status, core::move(output), core::move(error)};
}

io::Error Command::replace() {
    Prepared prepared;
    if (auto r = prepare(prepared); !r)
        return r.error();
    io::OutputLock lock;  // until the other program is there
    (void)io::stdout().flush();
    return sys::replace_program(prepared.request);
}

Option<String> find_program(Str name) {
    if (name.is_empty() || text::contains(name, "/"))
        return core::none;
    for (Str directory : text::split(env::variable("PATH").value_or("/usr/bin:/bin"), ":")) {
        // An empty entry means the current directory.
        String path = text::concat(directory.is_empty() ? Str(".") : directory, "/", name);
        auto data = sys::metadata(path);
        if (!data || data->kind != sys::FileKind::file || !data->is_executable)
            continue;
        if (text::starts_with(path, "/"))
            return path;
        // The new program may have another current directory.
        auto current = env::current_directory();
        if (current)
            return text::concat(*current, "/", path);
    }
    return core::none;
}

}  // namespace process
