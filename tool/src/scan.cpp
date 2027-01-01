module cxx;

import core;
import algo;
import collections;
import fmt;
import io;
import json;
import text;

namespace cxx {

static Option<Str> string_in(const json::Value& object, Str key) {
    auto value = object.find(key);
    if (!value || value->kind != json::Kind::string)
        return core::none;
    return value->string.as_str();
}

Result<Vec<Scanned>> parse_scan(Str text) {
    constexpr Str unexpected = "unexpected output from clang-scan-deps";
    auto root = json::parse(text);
    if (!root)
        return Error(fmt::format("{}: {} at offset {}", unexpected, root.error(),
                                 root.error().position));
    auto rules = root->find("rules");
    if (!rules)
        return Error(unexpected);
    Vec<Scanned> result;
    for (const json::Value& rule : rules->items) {
        auto output = string_in(rule, "primary-output");
        if (!output)
            return Error(unexpected);
        Scanned scanned{String(*output), {}};
        if (auto provides = rule.find("provides"); provides && !provides->items.is_empty()) {
            auto name = string_in(provides->items[0], "logical-name");
            if (!name)
                return Error(unexpected);
            scanned.module.provides = String(*name);
        }
        if (auto imports = rule.find("requires"))
            for (const json::Value& item : imports->items) {
                auto name = string_in(item, "logical-name");
                if (!name)
                    return Error(unexpected);
                scanned.module.imports.emplace(*name);
            }
        result.push(core::move(scanned));
    }
    return result;
}

Result<Vec<ModuleInfo>> scan(const Toolchain& toolchain, Str directory, const Vec<ScanFile>& files,
                             Str database) {
    using json::quote;
    const auto flags = toolchain.compile_flags({0, false});
    String entries;
    for (const ScanFile& file : files) {
        String object = text::concat(file.path, ".o");
        auto command = strings({toolchain.clang});
        command.append(flags);
        command.append(file.flags);
        append(command, {"-c", file.path, "-o", object});
        fmt::append(entries,
                    "{}\n{{\"directory\": {}, \"file\": {}, \"output\": {}, \"arguments\": [{}]}}",
                    entries.is_empty() ? Str() : Str(","), quote(directory), quote(file.path),
                    quote(object),
                    text::join(algo::map(command, [](Str a) { return quote(a); }), ", "));
    }
    if (auto r = os::write_file(database, text::concat("[", entries, "\n]\n")); !r)
        return r.error();

    auto output = os::capture(toolchain.scan_deps,
                              strings({"-format=p1689", "-compilation-database", database}),
                              directory);
    if (!output)
        return output.error();
    if (output->status != 0) {
        io::eprint("{}", output->err);
        return Error("the source files cannot be scanned for imports");
    }
    auto scanned = parse_scan(output->out);
    if (!scanned)
        return scanned.error();

    Map<String, ModuleInfo> modules;
    for (Scanned& s : *scanned)
        modules.insert(core::move(s.output), core::move(s.module));
    Vec<ModuleInfo> result;
    for (const ScanFile& file : files) {
        auto module_info = modules.take(text::concat(file.path, ".o"));
        if (!module_info)
            return Error("clang-scan-deps gave no result for this file", file.path);
        result.push(*core::move(module_info));
    }
    return result;
}

}  // namespace cxx
