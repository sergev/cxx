// Package `cli`: options, arguments and commands of a program, with help text.
//
//     bool quiet = false;
//     core::u32 threads = 4;
//     collections::Vec<text::String> files;
//
//     cli::Parser parser("pack", "Compresses files.");
//     parser.flag("-q, --quiet", quiet, "Show only errors");
//     parser.option("-j, --threads <n>", threads, "How many files at once");
//     parser.argument("<file>...", files, "What to compress");
//     if (auto status = parser.run())
//         return *status;
//
// Options are declared as the help text shows them. What the user has written is then in the
// variables. `run` also answers --help, and reports mistakes.
export module cli;

export import :error;
export import :target;
export import :parser;
