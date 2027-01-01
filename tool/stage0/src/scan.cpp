#include "scan.hpp"

#include <algorithm>

#include "json.hpp"
#include "os.hpp"
#include "text.hpp"

static const std::string* string_in(const json::Value& object, std::string_view key) {
    auto value = object.find(key);
    return value && value->kind == json::Kind::string ? &value->string : nullptr;
}

Result<std::vector<Scanned>> parse_scan(std::string_view text) {
    const Error unexpected{"unexpected output from clang-scan-deps"};
    auto root = json::parse(text);
    if (!root)
        return Error{unexpected.message + ": " + root.error().message};
    auto rules = root->find("rules");
    if (!rules)
        return unexpected;
    std::vector<Scanned> result;
    for (const auto& rule : rules->items) {
        auto output = string_in(rule, "primary-output");
        if (!output)
            return unexpected;
        Scanned scanned{*output, {}};
        if (auto provides = rule.find("provides"); provides && !provides->items.empty()) {
            auto name = string_in(provides->items[0], "logical-name");
            if (!name)
                return unexpected;
            scanned.module.provides = *name;
        }
        if (auto imports = rule.find("requires"))
            for (const auto& item : imports->items) {
                auto name = string_in(item, "logical-name");
                if (!name)
                    return unexpected;
                scanned.module.imports.push_back(*name);
            }
        result.push_back(scanned);
    }
    return result;
}

Result<std::vector<ModuleInfo>> scan(const Toolchain& toolchain, const std::string& dir,
                                     const std::vector<ScanFile>& files,
                                     const std::string& database) {
    std::string entries;
    for (const auto& [file, flags] : files) {
        std::vector<std::string> command = toolchain.compile_flags({0, false});
        command.insert(command.end(), flags.begin(), flags.end());
        command.insert(command.begin(), toolchain.clang);
        command.insert(command.end(), {"-c", file, "-o", file + ".o"});
        std::string arguments;
        for (const auto& arg : command)
            arguments += (arguments.empty() ? "" : ", ") + quote(arg);
        entries += std::string(entries.empty() ? "" : ",") + "\n{\"directory\": " + quote(dir) +
                   ", \"file\": " + quote(file) + ", \"output\": " + quote(file + ".o") +
                   ", \"arguments\": [" + arguments + "]}";
    }
    if (auto r = os::write_file(database, "[" + entries + "\n]\n"); !r)
        return r.error();

    auto output = os::capture({toolchain.scan_deps, "-format=p1689", "-compilation-database",
                               database},
                              dir);
    if (!output)
        return output.error();
    if (output->status != 0) {
        os::print_error(output->err);
        return Error{"the source files cannot be scanned for imports"};
    }
    auto scanned = parse_scan(output->out);
    if (!scanned)
        return scanned.error();

    std::vector<ModuleInfo> result;
    for (const auto& [file, flags] : files) {
        auto found = std::ranges::find(*scanned, file + ".o", &Scanned::output);
        if (found == scanned->end())
            return Error{"clang-scan-deps gave no result for this file", file};
        result.push_back(found->module);
    }
    return result;
}
