// Writes a file with JSON again, with a line for each member and item.
//
//   format <file> [line]
//
// With "line", everything is in one line. Without arguments it shows a small example.
import core;
import env;
import fs;
import io;
import json;

int main() {
    auto arguments = env::arguments();
    if (arguments.is_empty()) {
        json::Value user;
        user.set("name", "Ann");
        user.set("age", 31);
        user.find_or_insert("tags").push("new");
        io::print("{}", user.to_lines());
        return 0;
    }
    auto text = fs::read_text(arguments[0]);
    if (!text) {
        io::eprintln("error: {}", text.error());
        return 1;
    }
    auto value = json::parse(*text);
    if (!value) {
        io::eprintln("{}: byte {}: {}", arguments[0], value.error().position, value.error());
        return 1;
    }
    if (arguments.size() > 1)
        io::println("{}", *value);
    else
        io::print("{}", value->to_lines());
    return 0;
}
