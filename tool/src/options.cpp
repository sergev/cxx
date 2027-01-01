#include "options.hpp"

#include <algorithm>

const char help_text[] = R"(Create, build, run and test C++23 packages.

Usage:
    cxx new <name> [--lib]                Create a package
    cxx build [--release]                 Compile the package and its dependencies
    cxx run [--release] [-- args...]      Build, then run the program
    cxx test [--release] [filter]         Build and run the tests whose names contain
                                          the filter
    cxx publish                           Add the package to the repository

Options:
    --lib           Create a library instead of a program
    --release       Optimize
    --example name  Run examples/<name>.cpp instead of the program
    --features a,b  Enable features of the package (build, run and test)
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
    else if (command == "test")
        options.command = Command::test;
    else if (command == "publish")
        options.command = Command::publish;
    else
        return Error{"unknown command '" + command + "'", "", 0, help};

    bool builds = options.command == Command::build || options.command == Command::run ||
                  options.command == Command::test;
    bool takes_name = options.command == Command::create || options.command == Command::test;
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
        } else if (arg == "--features" && builds) {
            if (++i == args.size() || args[i].empty() || args[i].starts_with('-'))
                return Error{"'--features' needs a list of names such as 'a,b'", "", 0, help};
            for (std::size_t start = 0; start <= args[i].size();) {
                auto end = std::min(args[i].find(',', start), args[i].size());
                options.features.push_back(args[i].substr(start, end - start));
                start = end + 1;
            }
        } else if (arg == "--example" && options.command == Command::run) {
            if (++i == args.size() || args[i].empty() || args[i].starts_with('-'))
                return Error{"'--example' needs a name", "", 0, help};
            options.example = args[i];
        } else if (arg == "--lib" && options.command == Command::create) {
            options.library = true;
        } else if (arg.starts_with('-')) {
            return Error{"unknown option '" + arg + "' for 'cxx " + command + "'", "", 0, help};
        } else if (takes_name && options.name.empty()) {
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
