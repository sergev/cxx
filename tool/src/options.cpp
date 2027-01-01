#include "options.hpp"

const char help_text[] = R"(Create, build and run C++23 packages.

Usage:
    cxx new <name> [--lib]                Create a package
    cxx build [--release]                 Compile the package and its dependencies
    cxx run [--release] [-- args...]      Build, then run the program

Options:
    --lib           Create a library instead of a program
    --release       Optimize
    -h, --help      Show this text
    -V, --version   Show the version
)";

Result<Options> parse_options(const std::vector<std::string>& args) {
    const std::string help = "'cxx --help' lists the commands and options";
    Options options;
    if (args.empty())
        return options;

    const std::string& command = args[0];
    if (command == "-h" || command == "--help" || command == "help")
        return options;
    if (command == "-V" || command == "--version")
        options.command = Command::version;
    else if (command == "new")
        options.command = Command::create;
    else if (command == "build")
        options.command = Command::build;
    else if (command == "run")
        options.command = Command::run;
    else
        return Error{"unknown command '" + command + "'", "", 0, help};

    bool builds = options.command == Command::build || options.command == Command::run;
    for (std::size_t i = 1; i < args.size(); i++) {
        const std::string& arg = args[i];
        if (arg == "-h" || arg == "--help") {
            options.command = Command::help;
            return options;
        }
        if (arg == "--" && options.command == Command::run) {
            options.arguments.assign(args.begin() + i + 1, args.end());
            break;
        }
        if (arg == "--release" && builds) {
            options.release = true;
        } else if (arg == "--lib" && options.command == Command::create) {
            options.library = true;
        } else if (arg.starts_with('-')) {
            return Error{"unknown option '" + arg + "' for 'cxx " + command + "'", "", 0, help};
        } else if (options.command == Command::create && options.name.empty()) {
            options.name = arg;
        } else {
            return Error{"unexpected argument '" + arg + "'", "", 0,
                         options.command == Command::run
                             ? "put arguments for the program after '--'"
                             : help};
        }
    }
    if (options.command == Command::create && options.name.empty())
        return Error{"'cxx new' needs the name of the package", "", 0, help};
    return options;
}
