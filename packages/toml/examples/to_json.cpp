// Shows a file with TOML as JSON, where each value has its type.
//
//   to_json <file>
//
// tests/suite.py uses this. Without arguments it shows a small example.
import core;
import env;
import fmt;
import fs;
import io;
import json;
import text;
import time;
import toml;

using core::Str;
using text::String;
using toml::Kind;

static String time_text(const toml::Value& value) {
    switch (value.kind) {
    case Kind::date: return fmt::format("{}", value.date);
    case Kind::time: return fmt::format("{}", value.time);
    case Kind::local_date_time: return fmt::format("{}T{}", value.date, value.time);
    default: return fmt::format("{}", time::DateTime(value.date, value.time, value.offset_minutes));
    }
}

static json::Value typed(Str type, Str text) {
    json::Value result;
    result.set("type", type);
    result.set("value", text);
    return result;
}

static json::Value to_json(const toml::Value& value) {
    json::Value result;
    switch (value.kind) {
    case Kind::table:
        result.kind = json::Kind::object;
        for (const toml::Value& member : value.members)
            result.set(member.key, to_json(member));
        return result;
    case Kind::array:
        result.kind = json::Kind::array;
        for (const toml::Value& item : value.items)
            result.push(to_json(item));
        return result;
    case Kind::string: return typed("string", value.string);
    case Kind::integer: return typed("integer", fmt::format("{}", value.integer));
    case Kind::floating: return typed("float", fmt::format("{}", value.floating));
    case Kind::boolean: return typed("bool", fmt::format("{}", value.boolean));
    case Kind::date_time: return typed("datetime", time_text(value));
    case Kind::local_date_time: return typed("datetime-local", time_text(value));
    case Kind::date: return typed("date-local", time_text(value));
    case Kind::time: return typed("time-local", time_text(value));
    }
    return result;
}

int main() {
    auto arguments = env::arguments();
    String text("released = 2026-12-31\nsize.width = 80\n");
    if (!arguments.is_empty()) {
        auto file = fs::read_text(arguments[0]);
        if (!file) {
            io::eprintln("error: {}", file.error());
            return 1;
        }
        text = *core::move(file);
    }
    auto root = toml::parse(text);
    if (!root) {
        io::eprintln("line {}: {}", root.error().line, root.error());
        return 1;
    }
    io::print("{}", to_json(*root).to_lines());
    return 0;
}
