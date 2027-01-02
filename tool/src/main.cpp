import core;
import collections;
import cxx;
import env;
import fmt;
import io;

using namespace cxx;

// Builds something from the package in the current directory. If that succeeds, calls a function
// with the directory of the package and the path of the program.
static Result<int> build_and(const Options& options, const Goal& goal, bool quiet,
                             core::FunctionRef<Result<int>(Str directory, Str program)> use) {
    auto directory = find_package_root(current_directory());
    if (!directory)
        return directory.error();
    auto program = build(*directory, {.release = options.release,
                                      .goal = goal,
                                      .features = options.features.clone(),
                                      .sanitizers = options.sanitizers.clone(),
                                      .quiet = quiet});
    if (!program)
        return program.error();
    return use(*directory, *program);
}

// Says so if a program was killed: it could not do this itself, and here is no shell that does.
static Result<int> explain(Result<int> status, const Options& options) {
    constexpr int illegal_instruction = 128 + 4, trap = 128 + 5;
    if (!status || *status <= 128)
        return status;
    // On Linux, the sanitizers can only stop a program, without any message.
    if (os::is_macos || options.sanitizers.is_empty() ||
        (*status != illegal_instruction && *status != trap)) {
        io::eprintln("error: the program was killed by signal {}", *status - 128);
        return status;
    }
    return Error("the program did something undefined, and was stopped", "", 0,
                 "a debugger such as lldb shows what and where");
}

static Result<int> execute(const Options& options) {
    switch (options.command) {
    case Command::help:
        io::print("{}", options.help);
        return exit_success;
    case Command::version:
        io::println("cxx {}", tool_version);
        return exit_success;
    case Command::build:
        return build_and(options, {}, false, [](Str, Str) -> Result<int> { return exit_success; });
    case Command::check:
        return build_and(options, {.check = true}, false, [](Str, Str) -> Result<int> { return exit_success; });
    case Command::clean: {
        auto directory = find_package_root(current_directory());
        if (!directory)
            return directory.error();
        if (auto r = clean(*directory); !r)
            return r.error();
        return exit_success;
    }
    case Command::run:
        return build_and(options, {.example = options.example}, true, [&](Str directory, Str program) -> Result<int> {
            if (program.is_empty())
                return Error("the package is a library, so there is nothing to run", directory, 0,
                             "a program has the file src/main.cpp");
            if (!os::is_macos && !options.sanitizers.is_empty())
                return explain(os::run(program, options.arguments), options);
            // The program takes the place of this process, so its exit status is passed on.
            return os::replace(program, options.arguments);
        });
    case Command::test:
        return build_and(options, {.tests = true}, true, [&](Str directory, Str program) -> Result<int> {
            auto arguments = options.name.is_empty() ? Vec<String>() : strings({options.name});
            // Tests run in the directory of the package, so that they find their files.
            return explain(os::run(program, arguments, directory), options);
        });
    case Command::install:
        for (Str package : options.packages) {
            auto message = install_package(package);
            if (!message)
                return message.error();
            io::println("{}", *message);
        }
        return exit_success;
    case Command::publish: {
        auto directory = find_package_root(current_directory());
        if (!directory)
            return directory.error();
        auto message = publish_package(*directory);
        if (!message)
            return message.error();
        io::println("{}", *message);
        return exit_success;
    }
    case Command::add:
    case Command::remove:
    case Command::update: {
        auto directory = find_package_root(current_directory());
        if (!directory)
            return directory.error();
        auto messages = options.command == Command::add
                            ? add_packages(*directory, options.packages, options.dev)
                        : options.command == Command::remove
                            ? remove_packages(*directory, options.packages)
                            : update_packages(*directory, options.packages);
        if (!messages)
            return messages.error();
        for (Str message : *messages)
            io::println("{}", message);
        return exit_success;
    }
    case Command::tree: {
        auto directory = find_package_root(current_directory());
        if (!directory)
            return directory.error();
        auto packages = load_packages(*directory, {.list = true});
        if (!packages)
            return packages.error();
        if (options.name.is_empty()) {
            io::print("{}", format_tree(*packages));
            return exit_success;
        }
        String users = format_users(*packages, options.name);
        if (users.is_empty())
            return Error(fmt::format("the package '{}' is not used", options.name));
        io::print("{}", users);
        return exit_success;
    }
    case Command::create:
        if (auto r = create_package(current_directory(), options.name, options.library); !r)
            return r.error();
        io::println("Created {} '{}'", options.library ? Str("library") : Str("program"), options.name);
        return exit_success;
    }
    return exit_failure;
}

int main() {
    Vec<Str> arguments;
    for (Str argument : env::arguments())
        arguments.push(argument);
    auto options = parse_options(arguments);
    if (!options)
        return report(options.error(), exit_usage);
    auto status = execute(*options);
    return status ? *status : report(status.error());
}
