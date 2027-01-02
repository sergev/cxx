module cxx;

import core;
import algo;
import collections;
import fmt;
import fs;
import json;
import text;

namespace cxx {

static constexpr Str module_option = "-fmodule-file=";

namespace {

// Knows which compiled modules exist. Most files need the same ones, so it looks once for each.
class Modules {
public:
    explicit Modules(Str directory) : directory_(directory) {}

    // Whether all modules exist that the arguments name.
    bool has_all(const auto& arguments) {
        return algo::all(arguments, [&](Str argument) {
            auto option = text::strip_prefix(argument, module_option);
            if (!option)
                return true;
            auto parts = text::split_once(*option, "=");
            return parts && exists(parts->after);
        });
    }

private:
    bool exists(Str file) {
        if (auto known = known_.find(file))
            return *known;
        bool result = fs::exists(fs::join(directory_, file));
        known_.insert(String(file), result);
        return result;
    }

    Str directory_;
    Map<String, bool> known_{};
};

}  // namespace

static String format_entry(Str directory, Str file, const auto& arguments) {
    using json::quote;
    return fmt::format("{{\"directory\": {}, \"file\": {}, \"arguments\": [{}]}}", quote(directory),
                       quote(file),
                       text::join(algo::map(arguments, [](Str a) { return quote(a); }), ", "));
}

// The entries whose source and modules still exist, by the names of their files.
static Map<String, String> usable_entries(Str directory, Str text, Modules& modules) {
    Map<String, String> result;
    auto root = json::parse(text);
    if (!root)
        return result;
    for (const json::Value& entry : root->items) {
        auto file = entry.find("file"), arguments = entry.find("arguments");
        if (!file || !arguments || !fs::exists(fs::join(directory, file->string)))
            continue;
        auto words = algo::collect<Vec<Str>>(
            algo::map(arguments->items, [](const json::Value& v) { return v.string.as_str(); }));
        if (modules.has_all(words))
            result.insert(file->string.clone(), format_entry(directory, file->string, words));
    }
    return result;
}

String generate_database(const Plan& plan, const Toolchain& toolchain, Str directory, Str old) {
    Modules modules(directory);
    auto others = usable_entries(directory, old, modules);
    Vec<String> entries;
    for (auto [i, unit] : algo::enumerate(plan.units)) {
        auto arguments = strings({toolchain.clang});
        arguments.append(compile_arguments(plan, toolchain, i));
        auto before = others.take(unit.path);
        if (before && !modules.has_all(arguments))
            entries.push(*core::move(before));
        else
            entries.push(format_entry(directory, unit.path, arguments));
    }
    for (auto [file, entry] : others)
        entries.push(entry.clone());
    return fmt::format("[\n{}\n]\n", text::join(entries, ",\n"));
}

}  // namespace cxx
