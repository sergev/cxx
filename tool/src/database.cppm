// Writes compile_commands.json, which tells clangd and other programs how each file is compiled.
export module cxx:database;

import core;
import :error;
import :ninja;
import :toolchain;

export namespace cxx {

// The text of the file after a build. `directory` is the main package. `old` is the present text,
// or "": it has files that are not in this plan, such as tests. An entry is only useful if all
// compiled modules that it names exist. So after a failed build, a file keeps its old entry.
String generate_database(const Plan& plan, const Toolchain& toolchain, Str directory, Str old);

}  // namespace cxx
