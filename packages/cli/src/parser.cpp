module cli;

import core;
import alloc;
import collections;
import env;
import fmt;
import io;
import text;

namespace cli {

static bool is_letter_or_digit(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

// Such as "max-size".
static bool is_name(Str text) {
    for (char c : text)
        if (!is_letter_or_digit(c) && c != '-' && c != '_')
            return false;
    return !text.is_empty() && text[0] != '-';
}

static bool is_value_name(Str text) {
    return text.size() > 2 && text::starts_with(text, "<") && text::ends_with(text, ">") &&
           !text::contains(text, " ");
}

Parser::Parser(Str name, Str description) : name_(name), description_(description) {}
Parser::~Parser() = default;

// Declaring

void Parser::add(Str names, Str value, HandlerBox handler, Str help, Location at) {
    Setting setting{.value = String(value), .help = String(help), .handler = core::move(handler)};
    for (Str name : text::split(names, ", ")) {
        auto rest = text::strip_prefix(name, "--");
        if (rest && is_name(*rest) && setting.name.is_empty())
            setting.name = String(*rest);
        else if (name.size() == 2 && name[0] == '-' && is_letter_or_digit(name[1]) &&
                 setting.letter == 0 && setting.name.is_empty())
            setting.letter = name[1];
        else
            core::panic("an option must have a form such as \"-j, --threads <n>\"", at);
    }
    // It is possible together with those of the commands before and after it.
    core::check((setting.letter == 0 || !is_used(setting.letter)) &&
                    (setting.name.is_empty() || !is_used(setting.name.as_str())) &&
                    !is_used_below(setting),
                "an option with this name exists already", at);
    settings_.push(core::move(setting));
}

void Parser::add_flag(Str names, HandlerBox handler, Str help, Location at) {
    add(names, "", core::move(handler), help, at);
}

void Parser::add_option(Str names, HandlerBox handler, Str help, Location at) {
    auto space = text::last_position_of(names, " ");
    core::check(space && is_value_name(names.slice_from(*space + 1)),
                "an option must have a form such as \"-j, --threads <n>\"", at);
    add(names.slice(0, *space), names.slice_from(*space + 1), core::move(handler), help, at);
}

void Parser::add_argument(Str name, HandlerBox handler, Str help, Location at) {
    Str value = name;
    bool is_optional = false, is_repeated = false;
    if (text::starts_with(value, "[") && text::ends_with(value, "]")) {
        value = value.slice(1, value.size() - 1);
        is_optional = true;
    }
    if (auto rest = text::strip_suffix(value, "...")) {
        value = *rest;
        is_repeated = true;
    }
    core::check(is_value_name(value),
                "an argument must have a form such as \"<file>\", \"[<file>]\", \"<file>...\" or "
                "\"[<file>...]\"", at);
    core::check(commands_.is_empty(), "a Parser with commands has no arguments", at);
    if (auto last = operands_.last()) {
        core::check(!last->is_repeated, "nothing can follow an argument with \"...\"", at);
        core::check(is_optional || !last->is_optional,
                    "an argument that must be there cannot follow one that can be missing", at);
    }
    core::check(!is_repeated || handler->takes_many,
                "an argument with \"...\" needs a Vec or a function", at);
    operands_.push({String(value), String(name), is_optional, is_repeated, String(help),
                    core::move(handler)});
}

Parser& Parser::command(Str name, Str description, Location at) {
    core::check(is_name(name), "the name of a command can only have letters, digits and '-'", at);
    core::check(operands_.is_empty(), "a Parser with arguments has no commands", at);
    for (const auto& other : commands_)
        core::check(other->name_ != name, "a command with this name exists already", at);
    auto& command = commands_.push(alloc::Box<Parser>::make(name, description));
    command->parent_ = *this;
    return *command;
}

void Parser::version(Str version) {
    version_ = String(version);
}

// Looking up

const Parser& Parser::root() const {
    const Parser* parser = this;
    while (parser->parent_)
        parser = &*parser->parent_;
    return *parser;
}

String Parser::full_name() const {
    return parent_ ? text::concat(parent_->full_name(), " ", name_) : name_.clone();
}

Option<const Setting&> Parser::find(char letter) const {
    for (const Parser* parser = this;; parser = &*parser->parent_) {
        for (const Setting& setting : parser->settings_)
            if (setting.letter == letter)
                return setting;
        if (!parser->parent_)
            return core::none;
    }
}

Option<const Setting&> Parser::find(Str name) const {
    for (const Parser* parser = this;; parser = &*parser->parent_) {
        for (const Setting& setting : parser->settings_)
            if (setting.name == name)
                return setting;
        if (!parser->parent_)
            return core::none;
    }
}

// Whether a command has an option with one of these names.
bool Parser::is_used_below(const Setting& other) const {
    for (const auto& command : commands_) {
        for (const Setting& setting : command->settings_)
            if ((other.letter != 0 && setting.letter == other.letter) ||
                (!other.name.is_empty() && setting.name == other.name))
                return true;
        if (command->is_used_below(other))
            return true;
    }
    return false;
}

bool Parser::has_digits() const {
    for (char digit = '0'; digit <= '9'; digit++)
        if (is_used(digit))
            return true;
    return false;
}

// How many letters must be added, removed or replaced to make one text from the other.
static usize distance(Str a, Str b) {
    collections::Vec<usize> row;  // for the letters of `a` so far, and each beginning of `b`
    for (usize i = 0; i <= b.size(); i++)
        row.push(i);
    for (usize i = 0; i < a.size(); i++) {
        usize diagonal = row[0];
        row[0] = i + 1;
        for (usize j = 0; j < b.size(); j++) {
            const usize replaced = diagonal + (a[i] != b[j]);
            diagonal = row[j + 1];
            row[j + 1] = core::min(replaced, core::min(row[j], row[j + 1]) + 1);
        }
    }
    return row[b.size()];
}

// Remembers the name that is most similar to what the user has written.
struct Similar {
    Str wanted;
    Str best{};
    // With more differences than these, the names have nothing to do with each other.
    usize least = wanted.size() < 2 ? 0 : (wanted.size() + 2) / 3 + 1;

    void look_at(Str name) {
        // The time grows with both sizes, and a very long name is not similar to anything.
        if (wanted.size() > name.size() + least)
            return;
        if (const usize d = distance(wanted, name); d < least) {
            least = d;
            best = name;
        }
    }
};

Error Parser::unknown_option(Str argument) const {
    String description = fmt::format("unknown option '{}'", argument);
    if (auto name = text::strip_prefix(argument, "--")) {
        Similar similar{*name};
        for (const Parser* parser = this;; parser = &*parser->parent_) {
            for (const Setting& setting : parser->settings_)
                if (!setting.name.is_empty())
                    similar.look_at(setting.name);
            if (!parser->parent_)
                break;
        }
        similar.look_at("help");
        if (!root().version_.is_empty())
            similar.look_at("version");
        if (!similar.best.is_empty())
            fmt::append(description, "; did you mean '--{}'?", similar.best);
    }
    return {ErrorKind::unknown_option, core::move(description)};
}

// Reading

void Parser::forget() {
    is_chosen_ = false;
    operand_count_ = 0;
    chosen_ = core::none;
    for (auto& command : commands_)
        command->forget();
}

static Result<void> give(Handler& handler, Str name, Str value) {
    auto result = handler.take(value);
    if (!result)
        return Error{ErrorKind::invalid_value,
                     fmt::format("wrong value '{}' for '{}': {}", value, name, result.error())};
    return {};
}

Result<void> Parser::take_operand(Str argument) {
    usize index = operand_count_;
    if (index >= operands_.size()) {
        if (operands_.is_empty() || !operands_.last()->is_repeated)
            return Error{ErrorKind::unexpected_argument,
                         fmt::format("unexpected argument '{}'", argument)};
        index = operands_.size() - 1;
    }
    operand_count_++;
    return give(*operands_[index].handler, operands_[index].value, argument);
}

Result<void> Parser::check_end() const {
    if (!commands_.is_empty())
        return Error{ErrorKind::missing_command, String("a command is missing")};
    if (operand_count_ < operands_.size() && !operands_[operand_count_].is_optional)
        return Error{ErrorKind::missing_argument,
                     fmt::format("the argument {} is missing", operands_[operand_count_].value)};
    return {};
}

static bool is_negative_number(Str argument) {
    const usize start = argument[1] == '.' ? 2 : 1;
    return argument.size() > start && argument[start] >= '0' && argument[start] <= '9';
}

Result<Outcome> Parser::parse(Span<const Str> arguments) {
    forget();
    chosen_ = *this;
    if (arguments.is_empty() && !commands_.is_empty())
        return Outcome::help;
    bool has_options = true;  // until "--"
    for (usize i = 0; i < arguments.size(); i++) {
        const Str argument = arguments[i];
        Parser& current = *chosen_;
        if (has_options && argument == "--") {
            has_options = false;
            continue;
        }
        if (!has_options || argument.size() < 2 || argument[0] != '-' ||
            (is_negative_number(argument) && !current.has_digits())) {
            if (current.commands_.is_empty()) {
                if (auto r = current.take_operand(argument); !r)
                    return core::move(r).error();
                continue;
            }
            Similar similar{argument};
            for (auto& command : current.commands_) {
                if (command->name_ == argument) {
                    command->is_chosen_ = true;
                    chosen_ = *command;
                }
                similar.look_at(command->name_);
            }
            if (&*chosen_ == &current)
                return Error{ErrorKind::unknown_command,
                             similar.best.is_empty()
                                 ? fmt::format("unknown command '{}'", argument)
                                 : fmt::format("unknown command '{}'; did you mean '{}'?", argument,
                                               similar.best)};
            continue;
        }
        // The value of an option is the rest of its argument, or the next one.
        auto take_value = [&](const Setting& setting, Str name, Option<Str> rest) -> Result<void> {
            if (!rest) {
                if (i + 1 == arguments.size())
                    return Error{ErrorKind::missing_value,
                                 fmt::format("the option '{}' needs a value {}", name,
                                             setting.value)};
                rest = arguments[++i];
            }
            return give(*setting.handler, name, *rest);
        };
        if (argument[1] == '-') {
            auto halves = text::split_once(argument, "=");
            const Str name = halves ? halves->before : argument;
            const Option<Str> value = halves ? Option<Str>(halves->after) : core::none;
            auto setting = current.find(name.slice_from(2));
            const bool is_help = !setting && name == "--help";
            const bool is_version = !setting && name == "--version" && !root().version_.is_empty();
            if (!setting && !is_help && !is_version)
                return current.unknown_option(name);
            if (value && (!setting || setting->value.is_empty()))
                return Error{ErrorKind::unexpected_value,
                             fmt::format("the option '{}' takes no value", name)};
            if (!setting)
                return is_help ? Outcome::help : Outcome::version;
            auto result = setting->value.is_empty() ? give(*setting->handler, name, "")
                                                    : take_value(*setting, name, value);
            if (!result)
                return core::move(result).error();
            continue;
        }
        for (usize k = 1; k < argument.size(); k++) {
            const char letter = argument[k];
            const char text[] = {'-', letter};
            // A letter that is not ASCII has several bytes, so then show everything.
            const Str name = is_letter_or_digit(letter) ? Str(text, 2) : argument;
            auto setting = is_letter_or_digit(letter) ? current.find(letter) : core::none;
            if (!setting) {
                if (letter == 'h')
                    return Outcome::help;
                if (letter == 'V' && !root().version_.is_empty())
                    return Outcome::version;
                return current.unknown_option(name);
            }
            const bool is_flag = setting->value.is_empty();
            const Str rest = argument.slice_from(k + 1);
            auto result = is_flag ? give(*setting->handler, name, "")
                                  : take_value(*setting, name,
                                               rest.is_empty() ? Option<Str>() : Option<Str>(rest));
            if (!result)
                return core::move(result).error();
            if (!is_flag)
                break;
        }
    }
    if (auto r = chosen_->check_end(); !r)
        return core::move(r).error();
    return Outcome::ready;
}

Option<i32> Parser::run() {
    collections::Vec<Str> arguments;
    for (Str argument : env::arguments())
        arguments.push(argument);
    auto outcome = parse(arguments);
    if (!outcome) {
        const String name = chosen_->full_name();
        io::eprintln("{}: {}\n'{} {}' shows what is possible", root().name_, outcome.error(), name,
                     chosen_->is_used("help") ? Str("-h") : Str("--help"));
        return 2;
    }
    switch (*outcome) {
    case Outcome::ready: return core::none;
    case Outcome::help: io::print("{}", help()); break;
    case Outcome::version: io::println("{} {}", root().name_, root().version_); break;
    }
    return 0;
}

// Describing

namespace {

struct Row {
    String left, right;
};

}  // namespace

// Appends words, in lines that begin after `indent` spaces. The first line has them already.
static void append_wrapped(String& out, Str text, usize indent, usize width) {
    bool is_first_line = true;
    for (Str line : text::split(text, "\n")) {
        if (!is_first_line)
            out.append(text::concat("\n", text::repeat(" ", line.is_empty() ? 0 : indent)));
        is_first_line = false;
        usize column = indent;
        for (Str word : text::split(line, " ")) {
            const usize size = text::count_characters(word);
            if (column > indent && column + 1 + size > width) {
                out.append(text::concat("\n", text::repeat(" ", indent)));
                column = indent;
            } else if (column > indent) {
                out.append(" ");
                column++;
            }
            out.append(word);
            column += size;
        }
    }
    out.append("\n");
}

static void append_rows(String& out, Str title, const collections::Vec<Row>& rows, usize width) {
    if (rows.is_empty())
        return;
    constexpr usize widest = 28;
    usize column = 0;
    for (const Row& row : rows)
        if (const usize size = text::count_characters(row.left); size <= widest)
            column = core::max(column, size);
    fmt::append(out, "\n{}:\n", title);
    for (const Row& row : rows) {
        fmt::append(out, "  {}", row.left);
        if (!row.right.is_empty()) {
            const usize size = text::count_characters(row.left);
            if (size > column)
                out.append(text::concat("\n", text::repeat(" ", column + 4)));
            else
                out.append(text::repeat(" ", column - size + 2));
            append_wrapped(out, row.right, column + 4, width);
        } else {
            out.append("\n");
        }
    }
}

// The explanation, with what the target knows about its values.
static String explain(Str help, const Handler& handler) {
    String result(help);
    if (!handler.choices.is_empty())
        fmt::append(result, "{}{}", result.is_empty() ? Str() : Str(": "), handler.choices);
    if (!handler.standard.is_empty())
        fmt::append(result, "{}(normally {})", result.is_empty() ? Str() : Str(" "),
                    handler.standard);
    return result;
}

String Parser::help(usize width) const {
    if (chosen_ && &*chosen_ != this)
        return chosen_->help(width);
    String out;
    if (!description_.is_empty()) {
        append_wrapped(out, description_, 0, width);
        out.append("\n");
    }
    fmt::append(out, "Usage: {} [options]", full_name());
    if (!commands_.is_empty())
        out.append(" <command>");
    collections::Vec<Row> operands, commands, options;
    for (const Operand& operand : operands_) {
        fmt::append(out, " {}", operand.shown);
        String help = explain(operand.help, *operand.handler);
        if (!help.is_empty())
            operands.push({operand.value.clone(), core::move(help)});
    }
    out.append("\n");
    for (const auto& command : commands_)
        commands.push({command->name_.clone(), command->description_.clone()});
    auto add_option = [&](char letter, Str name, Str value, String help) {
        String left;
        if (letter != 0)
            fmt::append(left, "-{}{}", letter, name.is_empty() ? Str() : Str(", "));
        else
            left.append("    ");
        if (!name.is_empty())
            fmt::append(left, "--{}", name);
        if (!value.is_empty())
            fmt::append(left, " {}", value);
        options.push({core::move(left), core::move(help)});
    };
    for (const Parser* parser = this;; parser = &*parser->parent_) {
        for (const Setting& setting : parser->settings_)
            add_option(setting.letter, setting.name, setting.value,
                       explain(setting.help, *setting.handler));
        if (!parser->parent_)
            break;
    }
    const bool has_h = !is_used('h'), has_help = !is_used("help");
    if (has_h || has_help)
        add_option(has_h ? 'h' : '\0', has_help ? Str("help") : Str(), "",
                   String("Show this text"));
    if (const bool has_v = !is_used('V'), has_version = !is_used("version");
        !root().version_.is_empty() && (has_v || has_version))
        add_option(has_v ? 'V' : '\0', has_version ? Str("version") : Str(), "",
                   String("Show the version"));
    append_rows(out, "Arguments", operands, width);
    append_rows(out, "Commands", commands, width);
    append_rows(out, "Options", options, width);
    if (!notes_.is_empty()) {
        fmt::append(out, "\n{}", notes_);
        if (!text::ends_with(notes_, "\n"))
            out.append("\n");
    }
    return out;
}

}  // namespace cli
