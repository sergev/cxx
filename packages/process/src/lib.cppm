// Package `process`: starting and controlling other programs.
//
//     auto result = process::Command("git").arguments({"status", "--short"}).capture();
//     if (result && result->status.is_success())
//         io::print("{}", *result->output_text());
//
// There is no shell in between, so arguments may contain any characters without quotes.
export module process;

export import :status;
export import :pipe;
export import :command;
