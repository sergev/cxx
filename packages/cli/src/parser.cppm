// Reading a command line, and describing it.
export module cli:parser;

import core;
import alloc;
import collections;
import text;
import :error;
import :target;

namespace cli {

struct Setting {
    char letter = 0;       // of "-q", or 0
    String name{};         // of "--quiet", or ""
    String value{};        // such as "<n>"; "" for a flag
    String help{};
    HandlerBox handler;
};

struct Operand {
    String value;  // such as "<file>", without anything around it
    String shown;  // such as "[<file>...]"
    bool is_optional, is_repeated;
    String help;
    HandlerBox handler;
};

}  // namespace cli

export namespace cli {

using core::i32, core::Location, core::Option, core::Span;

enum class Outcome : core::u8 {
    ready,    // the program can begin
    help,     // the user wants the help text
    version,  // or the version
};

// Describes the options, arguments and commands of a program, and reads what the user has written.
//
// The user can write:
//
//   - "--threads 4", "--threads=4", "-j 4" or "-j4". An option can come again; the last one counts.
//   - Several letters together: "-rn" is "-r -n".
//   - Options before, between and after the arguments.
//   - "--", after which nothing is an option. "-" alone is never one, and neither is a number such
//     as "-5", unless there are options with digits.
//
// The options --help and -h always exist, unless the program uses these names itself.
//
// The variables must outlive the calls of `parse` and `run`. Their values from before are the
// standard, which the help text shows. After an error, some of them have changed.
//
// The functions that declare something panic if it is not possible: if a name is used twice, or its
// form is wrong.
class Parser {
public:
    // The name of the program, and a sentence about it.
    explicit Parser(Str name, Str description = "");
    Parser(const Parser&) = delete;
    ~Parser();

    // An option without a value: "-q", "--quiet" or "-q, --quiet". The target is
    //
    //   - a bool, which becomes true,
    //   - an integer, which counts how often the option is there, or
    //   - a function without parameters, which is called each time.
    template <class T>
    void flag(Str names, T&& target, Str help, Location at = Location::here()) {
        add_flag(names, make_flag_handler(target), help, at);
    }

    // An option with a value: "-j, --threads <n>". The target is
    //
    //   - a number, a String, or a type with a function `parse` such as time::Date,
    //   - a Str, if the arguments live long enough; those of `run` always do,
    //   - an Option of these, to find out whether the option is there,
    //   - a Vec of these, which gets one more value each time,
    //   - `between` or `choice`, for values with limits, or
    //   - a function that takes a Str and returns core::Result<void, String>. It is called each
    //     time, in the order of the command line. Its error says what is wrong with the value, such
    //     as "not a checksum".
    template <class T>
    void option(Str names, T&& target, Str help, Location at = Location::here()) {
        add_option(names, make_handler(target), help, at);
    }

    // An argument that is not an option. The targets are the same. The name is
    //
    //   - "<file>", if it must be there,
    //   - "[<file>]", if it can be missing; these come after the others,
    //   - "<file>..." for one or more, or "[<file>...]" for any number. These can only be the last
    //     ones, and need a Vec or a function.
    template <class T>
    void argument(Str name, T&& target, Str help = "", Location at = Location::here()) {
        add_argument(name, make_handler(target), help, at);
    }

    // A command such as "build" in "cxx build". It has its own options and arguments, and even its
    // own commands. The options of this Parser are possible before and after it. A Parser with
    // commands has no arguments, and one of the commands must be there. Only if there is nothing at
    // all, the user gets the help text. The result lives as long as this Parser.
    Parser& command(Str name, Str description, Location at = Location::here());
    // Whether the user has chosen this command.
    bool is_chosen() const { return is_chosen_; }

    // Adds the options --version and -V, unless -V is used for something else.
    void version(Str version);
    // Something more for the end of the help text. It is shown as it is.
    void notes(Str text) { notes_ = String(text); }

    // Reads the arguments of the program. If it has nothing more to do, returns its exit status:
    //
    //   - 0 after printing the help text or the version,
    //   - 2 after printing what is wrong to standard error.
    Option<i32> run();
    // The same without printing anything.
    Result<Outcome> parse(Span<const Str> arguments);

    // The help text, in lines of at most `width` characters if possible. After `parse` or `run`,
    // this is the one for the command that was chosen.
    String help(usize width = 80) const;

private:
    void add_flag(Str names, HandlerBox handler, Str help, Location at);
    void add_option(Str names, HandlerBox handler, Str help, Location at);
    void add_argument(Str name, HandlerBox handler, Str help, Location at);
    void add(Str names, Str value, HandlerBox handler, Str help, Location at);
    Option<const Setting&> find(char letter) const;
    Option<const Setting&> find(Str name) const;
    bool is_used(char letter) const { return bool(find(letter)); }
    bool is_used(Str name) const { return bool(find(name)); }
    bool is_used_below(const Setting& other) const;
    bool has_digits() const;
    Error unknown_option(Str argument) const;
    Result<void> take_operand(Str argument);
    Result<void> check_end() const;
    const Parser& root() const;
    String full_name() const;
    void forget();

    String name_, description_, version_, notes_;
    Option<Parser&> parent_;
    collections::Vec<Setting> settings_;
    collections::Vec<Operand> operands_;
    collections::Vec<alloc::Box<Parser>> commands_;
    // What was read
    bool is_chosen_ = false;
    usize operand_count_ = 0;
    Option<Parser&> chosen_;
};

}  // namespace cli
