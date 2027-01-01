// The command line.
#pragma once

#include <string>
#include <vector>

#include "result.hpp"

enum class Command { help, version, create, build, run, test, publish };

struct Options {
    Command command = Command::help;
    bool release = false;                // build, run, test
    std::vector<std::string> features{};  // build, run, test
    std::string example{};               // run
    bool library = false;                // new
    std::string name{};                  // new; for test, the filter
    std::vector<std::string> arguments{};  // run: passed to the program
};

// `args` does not include the name of the program.
Result<Options> parse_options(const std::vector<std::string>& args);

extern const char help_text[];
