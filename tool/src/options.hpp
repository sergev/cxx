// The command line.
#pragma once

#include <string>
#include <vector>

#include "result.hpp"

enum class Command { help, version, create, build, run };

struct Options {
    Command command = Command::help;
    bool release = false;                // build, run
    bool library = false;                // new
    std::string name{};                  // new
    std::vector<std::string> arguments{};  // run: passed to the program
};

// `args` does not include the name of the program.
Result<Options> parse_options(const std::vector<std::string>& args);

extern const char help_text[];
