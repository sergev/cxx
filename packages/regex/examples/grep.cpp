// Prints the lines of standard input in which a pattern matches, and where:
//
//   grep <pattern>
//
// Without a pattern it does nothing.
import core;
import env;
import io;
import regex;
import text;

int main() {
    auto arguments = env::arguments();
    if (arguments.is_empty()) {
        io::println("usage: grep <pattern>");
        return 0;
    }
    auto pattern = regex::Regex::compile(arguments[0]);
    if (!pattern) {
        io::eprintln("position {}: {}", pattern.error().position, pattern.error());
        return 2;
    }
    text::String line;
    while (auto has_line = io::stdin().read_line(line)) {
        if (!*has_line)
            return 0;
        if (auto match = pattern->find(line))
            io::println("{}-{}: {}", match->position, match->end(), line);
    }
    return 1;
}
