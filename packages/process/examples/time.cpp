// Runs a program and shows how long it took: cxx run --example time -- sleep 1
import core;
import env;
import io;
import process;
import sys;

int main() {
    auto arguments = env::arguments();
    process::Command command(arguments.is_empty() ? core::Str("uname") : arguments[0]);
    for (core::usize i = 1; i < arguments.size(); i++)
        command.argument(arguments[i]);

    core::i64 start = sys::steady_clock();
    auto status = command.run();
    if (!status) {
        io::eprintln("cannot run the program: {}", status.error());
        return 127;
    }
    io::println("{}, {:.3} seconds", *status, double(sys::steady_clock() - start) / 1e9);
    return status->shell_code();
}
