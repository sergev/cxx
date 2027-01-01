// How errors are shown. The format and the exit status are described in docs/tool.md.
#pragma once

#include <string>

#include "result.hpp"

enum ExitStatus { exit_success = 0, exit_failure = 1, exit_usage = 2 };

// The text shown for an error. Files inside `current_dir` are shown relative to it.
std::string describe(const Error& error, const std::string& current_dir);

// Shows an error and returns `status`.
int report(const Error& error, int status = exit_failure);
