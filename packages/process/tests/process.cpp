import core;
import env;
import fmt;
import fs;
import io;
import process;
import sys;
import test;
import text;

using core::Str, core::usize;
using io::ErrorKind;
using process::Command, process::Stream;
using text::String;

static Command shell(Str script) {
    Command command("sh");
    command.argument("-c").argument(script);
    return command;
}

static String output_of(Command& command) {
    return *command.capture()->output_text();
}

static test::Case statuses{"exit status", [] {
    test::check(shell("true").run()->is_success());
    auto status = *shell("exit 7").run();
    test::check(!status.is_success() && !status.signal());
    test::equal(status.code(), 7);
    test::equal(fmt::format("{}", status), "exit status 7");
    status = *shell("kill -9 $$").run();
    test::equal(status.signal(), 9);
    test::equal(status.shell_code(), 137);
    test::equal(fmt::format("{}", status), "signal 9");
    test::check(Command("no-such-program").run().error().is(ErrorKind::not_found));
    test::check(Command("./no-such-program").run().error().is(ErrorKind::not_found));
    test::check(Command("./cxx.toml").run().error().is(ErrorKind::permission_denied));
    test::check(Command("sh").argument("a\0b").run().error().is(ErrorKind::invalid_input));
}};

static test::Case capturing{"capture", [] {
    auto result = *shell("echo out; echo err >&2; exit 2").capture();
    test::equal(*result.output_text(), "out\n");
    test::equal(*result.error_text(), "err\n");
    test::equal(result.status.code(), 2);
    result = *shell("echo a; echo b >&2").error(Stream::same_as_output()).capture();
    test::equal(*result.output_text(), "a\nb\n");
    test::check(result.error.is_empty());
    test::equal(*Command("printf").arguments({"%s|", "a b", "", "$x'\""}).capture()->output_text(),
                "a b||$x'\"|");
    test::check(shell("printf '\\377'").capture()->output_text().error().is_invalid_text());

    // much more than fits into a pipe, in all directions at once
    String large;
    while (large.size() < 1000000)
        large.append("0123456789abcde\n");
    result = *shell("tee /dev/stderr").capture(large);
    test::check(*result.output_text() == large && *result.error_text() == large);
    // a program that does not read its input
    test::check(shell("exec <&-; sleep 0.1").capture(large)->status.is_success());
}};

static test::Case surroundings{"directory and environment", [] {
    Command command = shell("pwd; echo $A-$B-$HOME");
    command.directory("/").variable("A", "1 2").variable("B", "x").remove_variable("HOME");
    test::equal(output_of(command), "/\n1 2-x-\n");
    test::equal(output_of(command), "/\n1 2-x-\n");  // can be used again
    Command empty("/usr/bin/env");
    empty.clear_variables().variable("ONLY", "this");
    test::equal(output_of(empty), "ONLY=this\n");
    // a relative path starts in the directory of the new program
    auto dir = *fs::TemporaryDirectory::create();
    *fs::write_text(dir.join("tool"), "#!/bin/sh\necho found\n");
    *fs::set_executable(dir.join("tool"), true);
    test::equal(output_of(Command("./tool").directory(dir.path())), "found\n");
}};

static test::Case streams{"streams", [] {
    auto dir = *fs::TemporaryDirectory::create();
    {
        auto file = *fs::File::create(dir.join("log"));
        auto to_file = Stream::to(file.handle());
        *shell("echo a; echo b >&2").output(to_file).error(Stream::same_as_output()).run();
        // the file takes the place of the input, and the other way round
        *shell("cat >&0").input(to_file).output(Stream::none()).error(Stream::none()).run();
    }
    test::equal(*fs::read_text(dir.join("log")), "a\nb\n");
    test::check(shell("cat; echo lost").input(Stream::none()).output(Stream::none()).run()
                    ->is_success());
    test::panics([] { Command("x").input(Stream::same_as_output()); });
}};

static test::Case children{"start", [] {
    auto child = *Command("cat").input(Stream::pipe()).output(Stream::pipe()).start();
    test::check(child.id() > 0 && !child.error);
    *child.input->write_text("one\n");
    io::BufferedReader reader(*child.output);
    String line;
    test::check(*reader.read_line(line));
    test::equal(line, "one");
    test::check(!*child.try_wait());
    *child.input->write_text("two");
    child.input.reset();
    test::equal(*reader.read_text(), "two");
    test::check(child.wait()->is_success() && child.wait()->is_success());
    test::check((*child.try_wait())->is_success());
    *child.kill();  // does nothing now

    auto sleeper = *Command("sleep").argument("100").start();
    *sleeper.terminate();
    test::equal(sleeper.wait()->signal(), 15);
}};

static test::Case replacing{"replace", [] {
    if (env::variable("REPLACE")) {
        io::print("before ");
        (void)shell("echo $0 after $REPLACE; exit 4").replace();
    }
    test::check(Command("no-such-program").replace().is(ErrorKind::not_found));
    // This program runs itself with only this test.
    Command self(env::program_name());
    auto result = *self.argument("replace").variable("REPLACE", "x").capture();
    test::equal(*result.output_text(), "before sh after x\n");
    test::equal(result.status.code(), 4);
}};

static test::Case searching{"find_program", [] {
    test::check(text::ends_with(*process::find_program("sh"), "/sh"));
    test::check(!process::find_program("no-such-program") && !process::find_program("bin/sh"));
}};
