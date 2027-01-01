import core;
import sys;
import test;

using namespace core;
using sys::ErrorKind;

static sys::Result<sys::ExitStatus> run_shell(const char* script, sys::Handle output = {1}) {
    const char* arguments[] = {"sh", "-c", script, nullptr};
    sys::ProgramRequest request{"/bin/sh", arguments, nullptr, nullptr};
    request.output = output;
    auto process = sys::start_program(request);
    if (!process)
        return process.error();
    return sys::wait_for(*process);
}

static test::Case ending{"how programs end", [] {
    test::equal(run_shell("exit 3")->code, 3);
    test::equal(run_shell("exit 3")->signal, 0);
    test::equal(run_shell("kill -9 $$")->signal, 9);
    const char* arguments[] = {"x", nullptr};
    sys::ProgramRequest request{"no/such/program", arguments, nullptr, nullptr};
    test::check(sys::start_program(request).error() == ErrorKind::not_found);
    request.program = "cxx.toml";
    test::check(sys::start_program(request).error() == ErrorKind::permission_denied);
    request.program = "/bin/sh";
    request.directory = "no/such/directory";
    test::check(sys::start_program(request).error() == ErrorKind::not_found);
    test::check(sys::process_id() > 0);
}};

static test::Case pipes{"pipes", [] {
    auto pipe = *sys::make_pipe();
    // The program gets no other files, so this would fail if it had the ends of the pipe.
    test::equal(run_shell("echo hello; for n in 3 4 5 6 7 8 9; do"
                          "  if (true >&$n) 2>/dev/null; then echo $n; fi; done",
                          pipe.write_end)->code, 0);
    u8 buffer[100];
    test::equal(*sys::read(pipe.read_end, buffer), 6u);

    *sys::set_nonblocking(pipe.read_end, true);
    test::check(sys::read(pipe.read_end, buffer).error() == ErrorKind::would_block);
    sys::PollItem items[] = {{pipe.read_end, true, false}, {pipe.write_end, false, true}};
    test::check(*sys::poll(items));
    test::check(!items[0].can_read && items[1].can_write);
    i64 start = sys::steady_clock();
    test::check(!*sys::poll(Span(items).slice(0, 1), 20'000'000));
    test::check(sys::steady_clock() - start >= 20'000'000);

    test::equal(*sys::write_to_pipe(pipe.write_end, bytes_of("x")), 1u);
    test::check(*sys::poll(Span(items).slice(0, 1)) && items[0].can_read);
    *sys::close(pipe.read_end);
    for (int i = 0; i < 2; i++)
        test::check(sys::write_to_pipe(pipe.write_end, bytes_of("x")).error() ==
                    ErrorKind::broken_pipe);
    *sys::close(pipe.write_end);
}};

static test::Case stopping{"stopping a program", [] {
    const char* arguments[] = {"sleep", "100", nullptr};
    auto process = *sys::start_program({"/bin/sleep", arguments, nullptr, nullptr});
    test::check(!*sys::try_wait_for(process));
    *sys::stop(process, sys::StopRequest::ask);
    test::equal(sys::wait_for(process)->signal, 15);
    test::check(!sys::wait_for(process));
}};
