// The command line.
export module cxx:options;

import core;
import :error;

export namespace cxx {

// The same as in cxx.toml.
inline constexpr Str tool_version = "0.2.0";

enum class Command : u8 { help, version, create, add, remove, update, tree, check, clean, build, run, test, install,
                          publish };

struct Options {
    Command command = Command::help;
    String help{};              // help: the text
    bool release = false;       // build, run, test
    Vec<String> features{};     // build, run, test, check
    Vec<String> sanitizers{};   // build, run, test
    String example{};           // run
    bool library = false;       // new
    String name{};              // new, tree; for test, the filter
    Vec<String> packages{};     // add, remove, update, install
    bool dev = false;           // add
    Vec<String> arguments{};    // run: passed to the program
};

// `arguments` does not include the name of the program.
Result<Options> parse_options(const Vec<Str>& arguments);

}  // namespace cxx
