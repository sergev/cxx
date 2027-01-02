module cxx;

import core;
import algo;
import cli;
import collections;
import fmt;
import text;

namespace cxx {

using Taken = core::Result<void, String>;

// Takes the value of an option that is a name. The next option is none.
static Taken take_name(String& target, Str name) {
    if (name.is_empty() || text::starts_with(name, "-"))
        return String("not a name");
    target = String(name);
    return {};
}

static Taken take_features(Vec<String>& features, Str names) {
    for (Str name : text::split(names, ",")) {
        if (name.is_empty() || text::starts_with(name, "-"))
            return String("not a list of names such as 'a,b'");
        features.emplace(name);
    }
    return {};
}

static Taken take_sanitizers(Vec<String>& sanitizers, Str names) {
    for (Str name : text::split(names, ",")) {
        if (name != "address" && name != "undefined" && name != "thread")
            return String("not address, undefined or thread");
        if (!algo::contains(sanitizers, name))
            sanitizers.emplace(name);
    }
    algo::sort(sanitizers);
    if (algo::contains(sanitizers, Str("address")) && algo::contains(sanitizers, Str("thread")))
        return String("address and thread do not work together");
    return {};
}

Result<Options> parse_options(const Vec<Str>& arguments) {
    Options options;
    cli::Parser parser("cxx", "Creates, builds, runs and tests C++23 packages.");
    parser.version(tool_version);

    struct Declared {
        Str name;
        Command command;
        const cli::Parser& parser;
    };
    Vec<Declared> commands;
    auto declare = [&](Command command, Str name, Str description) -> cli::Parser& {
        cli::Parser& result = parser.command(name, description);
        commands.push({name, command, result});
        return result;
    };
    auto add_release = [&](cli::Parser& command) {
        command.flag("--release", options.release, "Optimize");
    };
    auto add_features = [&](cli::Parser& command) {
        command.option("--features <names>",
                       [&options](Str names) { return take_features(options.features, names); },
                       "Enable features of the package, such as a,b");
    };
    auto add_sanitizers = [&](cli::Parser& command) {
        command.option("--sanitize <names>",
                       [&options](Str names) { return take_sanitizers(options.sanitizers, names); },
                       "Let the program look for its own mistakes: address, undefined or thread, "
                       "or two of them such as address,undefined");
    };
    constexpr Str package_help = "Its name, or also a version, such as io@0.1";

    auto& create = declare(Command::create, "new", "Create a package");
    create.flag("--lib", options.library, "Create a library instead of a program");
    create.argument("<name>", options.name);

    auto& add = declare(Command::add, "add", "Add dependencies to cxx.toml");
    add.flag("--dev", options.dev, "Only for tests and examples");
    add.argument("<package>...", options.packages, package_help);

    declare(Command::remove, "remove", "Remove dependencies from cxx.toml")
        .argument("<name>...", options.packages);
    declare(Command::update, "update", "Ask for the newest compatible versions")
        .argument("[<name>...]", options.packages, "Only these packages");
    declare(Command::tree, "tree", "Show which packages are used")
        .argument("[<name>]", options.name, "Show who needs this package");

    auto& build = declare(Command::build, "build", "Compile the package and its dependencies");
    add_release(build);
    add_features(build);
    add_sanitizers(build);

    add_features(declare(Command::check, "check",
                         "Find errors in all files, also tests and examples, without making a "
                         "program"));

    auto& run = declare(Command::run, "run", "Build, then run the program");
    add_release(run);
    run.option("--example <name>",
               [&options](Str name) { return take_name(options.example, name); },
               "Run examples/<name>.cpp instead of the program");
    add_features(run);
    add_sanitizers(run);
    run.argument("[<argument>...]", options.arguments,
                 "For the program. They must follow after --");

    auto& test = declare(Command::test, "test", "Build and run the tests");
    add_release(test);
    add_features(test);
    add_sanitizers(test);
    test.argument("[<filter>]", options.name, "Only the tests whose names contain this");

    declare(Command::clean, "clean", "Remove the directory build");
    declare(Command::install, "install",
            "Build programs from the repository, and put them into ~/.cxx/bin")
        .argument("<package>...", options.packages, package_help);
    declare(Command::publish, "publish", "Add the package to the repository");

    // `cxx help build` is `cxx build --help`.
    Vec<Str> words = arguments.clone();
    if (!words.is_empty() && words[0] == "help") {
        words.remove_range(0, 1);
        words.push("--help");
    }
    auto outcome = parser.parse(words);
    auto chosen = algo::find_if(commands, [](const Declared& c) { return c.parser.is_chosen(); });
    auto wrong = [&](Str message) {
        String command = chosen ? text::concat("cxx ", chosen->name) : String("cxx");
        return Error(message, "", 0, fmt::format("'{} --help' shows what is possible", command));
    };
    if (!outcome)
        return wrong(outcome.error().message());
    switch (*outcome) {
    case cli::Outcome::help: options.help = parser.help(); return options;
    case cli::Outcome::version: options.command = Command::version; return options;
    case cli::Outcome::ready: break;
    }
    options.command = chosen->command;
    if (options.command == Command::run) {
        // Otherwise `cxx run sum` would look as if it ran the example.
        const usize end = algo::position_of(words, Str("--")).value_or(words.size() - 1);
        if (options.arguments.size() > words.size() - 1 - end)
            return Error(fmt::format("unexpected argument '{}'", options.arguments[0]), "", 0,
                         "put arguments for the program after '--'");
    }
    return options;
}

}  // namespace cxx
