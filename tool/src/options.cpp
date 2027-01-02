module cxx;

import core;
import algo;
import collections;
import fmt;
import text;

namespace cxx {

const Str help_text = R"(Create, build, run and test C++23 packages.

Usage:
    cxx new <name> [--lib]                Create a package
    cxx add <name>[@<version>]... [--dev] Add dependencies to cxx.toml
    cxx remove <name>...                  Remove dependencies from cxx.toml
    cxx update [<name>...]                Ask for the newest compatible versions
    cxx tree [<name>]                     Show which packages are used, or who needs one
    cxx build [--release]                 Compile the package and its dependencies
    cxx check                             Find errors in all files, also tests and
                                          examples, without making a program
    cxx run [--release] [-- args...]      Build, then run the program
    cxx test [--release] [filter]         Build and run the tests whose names contain
                                          the filter
    cxx clean                             Remove the directory build
    cxx install <name>[@<version>]...     Build programs from the repository, and put
                                          them into ~/.cxx/bin
    cxx publish                           Add the package to the repository

Options:
    --lib           Create a library instead of a program
    --dev           Only for tests and examples
    --release       Optimize
    --sanitize a,b  Let the program look for its own mistakes: address, undefined or
                    thread (build, run, test)
    --example name  Run examples/<name>.cpp instead of the program
    --features a,b  Enable features of the package (build, check, run, test)
    -h, --help      Show this text
    -V, --version   Show the version
)";

static constexpr struct {
    Str name;
    Command command;
} commands[] = {
    {"new", Command::create},    {"add", Command::add},     {"remove", Command::remove},
    {"update", Command::update}, {"tree", Command::tree},   {"build", Command::build},
    {"check", Command::check},   {"run", Command::run},     {"test", Command::test},
    {"clean", Command::clean},   {"install", Command::install}, {"publish", Command::publish},
};

Result<Options> parse_options(const Vec<Str>& arguments) {
    constexpr Str help = "'cxx --help' lists the commands and options";
    auto wrong = [](Str message, Str note) { return Error(message, "", 0, note); };
    Options options;
    if (arguments.is_empty())
        return options;

    Str command = arguments[0];
    if (command == "-h" || command == "--help" || command == "help")
        return options;
    if (command == "-V" || command == "--version") {
        options.command = Command::version;
    } else {
        auto found = algo::find_if(commands, [&](const auto& c) { return c.name == command; });
        if (!found)
            return wrong(fmt::format("unknown command '{}'", command), help);
        options.command = found->command;
    }

    bool builds = options.command == Command::build || options.command == Command::run ||
                  options.command == Command::test;
    bool needs_packages = options.command == Command::add || options.command == Command::remove ||
                          options.command == Command::install;
    bool takes_packages = needs_packages || options.command == Command::update;
    bool takes_name = options.command == Command::create || options.command == Command::tree ||
                      options.command == Command::test;
    // Takes the value of the option before it. Nothing if it is missing.
    auto value_at = [&](usize i) -> Option<Str> {
        if (i >= arguments.size() || arguments[i].is_empty() || text::starts_with(arguments[i], "-"))
            return core::none;
        return arguments[i];
    };
    for (usize i = 1; i < arguments.size(); i++) {
        Str argument = arguments[i];
        if (argument == "-h" || argument == "--help") {
            options.command = Command::help;
            return options;
        }
        if (argument == "--" && options.command == Command::run) {
            for (Str rest : algo::skip(arguments, i + 1))
                options.arguments.emplace(rest);
            break;
        }
        if (argument == "--release" && builds) {
            options.release = true;
        } else if (argument == "--features" && (builds || options.command == Command::check)) {
            auto names = value_at(++i);
            if (!names)
                return wrong("'--features' needs a list of names such as 'a,b'", help);
            for (Str name : text::split(*names, ","))
                options.features.emplace(name);
        } else if (argument == "--sanitize" && builds) {
            auto names = value_at(++i);
            if (!names)
                return wrong("'--sanitize' needs 'address', 'undefined' or 'thread'", help);
            for (Str name : text::split(*names, ",")) {
                if (name != "address" && name != "undefined" && name != "thread")
                    return wrong(fmt::format("unknown sanitizer '{}'", name),
                                 "there are 'address', 'undefined' and 'thread'");
                if (!algo::contains(options.sanitizers, name))
                    options.sanitizers.emplace(name);
            }
            algo::sort(options.sanitizers);
            if (algo::contains(options.sanitizers, Str("address")) &&
                algo::contains(options.sanitizers, Str("thread")))
                return wrong("'address' and 'thread' do not work together", "use one after the other");
        } else if (argument == "--example" && options.command == Command::run) {
            auto name = value_at(++i);
            if (!name)
                return wrong("'--example' needs a name", help);
            options.example = String(*name);
        } else if (argument == "--lib" && options.command == Command::create) {
            options.library = true;
        } else if (argument == "--dev" && options.command == Command::add) {
            options.dev = true;
        } else if (text::starts_with(argument, "-")) {
            return wrong(fmt::format("unknown option '{}' for 'cxx {}'", argument, command), help);
        } else if (takes_packages) {
            options.packages.emplace(argument);
        } else if (takes_name && options.name.is_empty()) {
            options.name = String(argument);
        } else {
            return wrong(fmt::format("unexpected argument '{}'", argument),
                         options.command == Command::run
                             ? Str("put arguments for the program after '--'")
                             : help);
        }
    }
    if (options.command == Command::create && options.name.is_empty())
        return wrong("'cxx new' needs the name of the package", help);
    if (needs_packages && options.packages.is_empty())
        return wrong(fmt::format("'cxx {}' needs the name of a package", command), help);
    return options;
}

}  // namespace cxx
