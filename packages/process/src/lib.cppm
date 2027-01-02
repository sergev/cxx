// Package `process`: starting and controlling other programs, and being controlled.
//
//     auto result = process::Command("git").arguments({"status", "--short"}).capture();
//     if (result && result->status.is_success())
//         io::print("{}", *result->output_text());
//
//     auto signals = *process::Signals::create({process::Signal::interrupt});
//     signals.wait();    // for Ctrl-C
//
// There is no shell in between, so arguments may contain any characters without quotes.
export module process;

export import :status;
export import :pipe;
export import :command;
export import :signals;
