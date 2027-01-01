// How errors are shown. The format and the exit status are described in docs/tool.md.
export module cxx:report;

import core;
import :error;

export namespace cxx {

enum ExitStatus { exit_success = 0, exit_failure = 1, exit_usage = 2 };

// The text shown for an error. A file is shown relative to `current_directory` if that is
// shorter.
String describe(const Error& error, Str current_directory);

// Shows an error and returns `status`.
int report(const Error& error, int status = exit_failure);

// Shows something that the user should know, although the command goes on.
void warn(Str message, Str note = "");

// Where the program was started. "." if that directory does not exist any more.
String current_directory();

}  // namespace cxx
