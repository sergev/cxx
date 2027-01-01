#include "build.hpp"
#include "create.hpp"
#include "options.hpp"
#include "os.hpp"
#include "package.hpp"
#include "publish.hpp"
#include "report.hpp"

int main(int argc, char** argv) {
    auto options = parse_options({argv + 1, argv + argc});
    if (!options)
        return report(options.error(), exit_usage);

    switch (options->command) {
    case Command::help:
        os::print(help_text);
        return exit_success;
    case Command::version:
        os::print("cxx 0.1.0\n");
        return exit_success;
    case Command::build: {
        auto dir = find_package_root(os::current_directory());
        if (!dir)
            return report(dir.error());
        auto program = build(*dir, {.release = options->release, .features = options->features});
        return program ? exit_success : report(program.error());
    }
    case Command::run: {
        auto dir = find_package_root(os::current_directory());
        if (!dir)
            return report(dir.error());
        auto program = build(*dir, {.release = options->release,
                                    .goal = {.example = options->example},
                                    .features = options->features,
                                    .quiet = true});
        if (!program)
            return report(program.error());
        if (program->empty())
            return report({"the package is a library, so there is nothing to run", *dir, 0,
                           "a program has the file src/main.cpp"});
        // The program takes the place of this process, so its exit status is passed on.
        std::vector<std::string> command = {*program};
        command.insert(command.end(), options->arguments.begin(), options->arguments.end());
        return report(os::execute(command));
    }
    case Command::test: {
        auto dir = find_package_root(os::current_directory());
        if (!dir)
            return report(dir.error());
        auto program = build(*dir, {.release = options->release,
                                    .goal = {.tests = true},
                                    .features = options->features,
                                    .quiet = true});
        if (!program)
            return report(program.error());
        std::vector<std::string> command = {*program};
        if (!options->name.empty())
            command.push_back(options->name);
        // Tests run in the directory of the package, so that they find their files.
        auto status = os::run(command, *dir);
        return status ? *status : report(status.error());
    }
    case Command::publish: {
        auto dir = find_package_root(os::current_directory());
        if (!dir)
            return report(dir.error());
        auto message = publish_package(*dir);
        if (!message)
            return report(message.error());
        os::print(*message + "\n");
        return exit_success;
    }
    case Command::create:
        if (auto r = create_package(os::current_directory(), options->name, options->library); !r)
            return report(r.error());
        os::print("Created " + std::string(options->library ? "library" : "program") + " '" +
                  options->name + "'\n");
        return exit_success;
    }
    return exit_failure;
}
