// Starting programs.
export module process:command;

import core;
import collections;
import io;
import sys;
import text;
import :pipe;
import :status;

export namespace process {

using collections::Map, collections::Vec;
using text::String;

// Where a standard stream of the new program leads.
class Stream {
public:
    // The same place as for this program.
    static constexpr Stream inherit() { return {Kind::inherit, {}}; }
    // Nowhere: reading finds the end at once, and what is written disappears.
    static constexpr Stream none() { return {Kind::none, {}}; }
    // To this program, through a pipe. See `Child`.
    static constexpr Stream pipe() { return {Kind::pipe, {}}; }
    // An open file, such as `file.handle()` or sys::standard_error. It must stay open until the
    // program is started.
    static constexpr Stream to(sys::Handle file) { return {Kind::file, file}; }
    // Only for the error stream: the same place as the output.
    static constexpr Stream same_as_output() { return {Kind::output, {}}; }

private:
    friend class Command;
    enum class Kind : u8 { inherit, none, pipe, file, output };
    constexpr Stream(Kind kind, sys::Handle file) : kind_(kind), file_(file) {}
    Kind kind_;
    sys::Handle file_;
};

// A running program.
//
// If this is destroyed before `wait`, the program goes on, and the system keeps a record of it
// until this program ends.
class [[nodiscard]] Child {
public:
    // The number that the system gave it.
    i32 id() const { return process_.number; }

    // The pipes that the Command asked for.
    Option<PipeWriter> input;
    Option<PipeReader> output, error;

    // Closes the input, so that a program that reads it can finish, and waits for the end. First
    // read the other pipes up to their end: a program waits when they are full. May be called
    // again, and then returns the same.
    Result<Status> wait();
    // Returns nothing if the program is still running.
    Result<Option<Status>> try_wait();
    // Asks the program to end. It may save its work first, or refuse. Does nothing if it has
    // ended already.
    Result<void> terminate() { return stop(sys::StopRequest::ask); }
    // Ends it at once.
    Result<void> kill() { return stop(sys::StopRequest::force); }

private:
    friend class Command;
    explicit Child(sys::Process process) : process_(process) {}
    Result<void> stop(sys::StopRequest how);

    sys::Process process_;
    Option<Status> status_;
};

// What a program wrote, and how it ended.
struct Output {
    Status status;
    Vec<u8> output, error;

    // As text. Fail with "invalid text" if it is not UTF-8.
    Result<String> output_text() const;
    Result<String> error_text() const;
};

// Describes how to start a program. Can be used several times.
class [[nodiscard]] Command {
public:
    // The name of a program in PATH, or a path that contains "/". A relative path starts in the
    // directory given by `directory`.
    explicit Command(Str program) : program_(program) {}

    Command& argument(Str argument) {
        arguments_.emplace(argument);
        return *this;
    }
    // Adds several, from any range of texts.
    template <class R>
    Command& arguments(const R& arguments) {
        for (const auto& a : arguments)
            argument(a);
        return *this;
    }
    Command& arguments(std::initializer_list<Str> list) { return arguments<>(list); }

    // The current directory of the program. Normally that of this one.
    Command& directory(Str path);

    // Changes to the environment. Everything else is as in this program.
    Command& variable(Str name, Str value);
    Command& remove_variable(Str name);
    Command& clear_variables();

    // Where the standard streams lead. Normally they are inherited.
    Command& input(Stream stream);
    Command& output(Stream stream);
    Command& error(Stream stream);

    // Starts the program and does not wait. Fails with "file not found" if there is no such
    // program.
    Result<Child> start();
    // Runs the program until it ends. Streams that are pipes are closed.
    Result<Status> run();
    // Runs the program and collects its output and errors. Its input is `input`.
    Result<Output> capture(Str input = "");
    // Runs the program in place of this one. Returns only on failure. The destructors of this
    // program do not run, but what was printed to the standard output is written.
    io::Error replace();

private:
    struct Prepared;
    Result<void> prepare(Prepared& result) const;

    String program_;
    Vec<String> arguments_;
    Option<String> directory_;
    bool clear_variables_ = false;
    Map<String, Option<String>> variables_;  // nothing for those to remove
    Stream input_ = Stream::inherit(), output_ = Stream::inherit(), error_ = Stream::inherit();
};

// Looks for a program in the directories of the variable PATH.
Option<String> find_program(Str name);

}  // namespace process
