#include "build.hpp"
#include "options.hpp"
#include "os.hpp"
#include "package.hpp"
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
        auto program = build(*dir, {.release = options->release});
        return program ? exit_success : report(program.error());
    }
    case Command::create:
    case Command::run:
        break;
    }
    return report({"this command is not implemented yet"});
}
