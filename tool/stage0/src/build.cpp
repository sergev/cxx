#include "build.hpp"

#include <set>

#include "json.hpp"
#include "ninja.hpp"
#include "os.hpp"
#include "package.hpp"
#include "path.hpp"
#include "scan.hpp"
#include "sha256.hpp"
#include "text.hpp"
#include "toolchain.hpp"
#include "units.hpp"

namespace {

// Results of the last scan. They stay valid while the file and the compiler are the same.
class ScanCache {
public:
    ScanCache(std::string file, std::string compiler)
        : file_(std::move(file)), compiler_(std::move(compiler)) {
        auto text = os::read_file(file_);
        if (!text)
            return;
        auto root = json::parse(*text);
        if (!root)
            return;
        auto compiler_used = root->find("compiler");
        auto files = root->find("files");
        if (compiler_used && compiler_used->string == compiler_ && files)
            old_ = *files;
    }

    const json::Value* find(const std::string& path, const std::string& hash) const {
        auto entry = old_.find(path);
        if (!entry || !entry->find("hash") || entry->find("hash")->string != hash ||
            !entry->find("provides") || !entry->find("imports"))
            return nullptr;
        return entry;
    }

    void add(const std::string& path, const std::string& hash, const ModuleInfo& module) {
        std::string imports;
        for (const auto& name : module.imports)
            imports += (imports.empty() ? "" : ", ") + quote(name);
        new_ += std::string(new_.empty() ? "" : ",") + "\n" + quote(path) + ": {\"hash\": \"" + hash +
                "\", \"provides\": " + quote(module.provides) + ", \"imports\": [" + imports + "]}";
    }

    Result<void> save() const {
        return os::write_file(file_, "{\"compiler\": " + quote(compiler_) + ", \"files\": {" + new_ +
                                         "\n}}\n");
    }

private:
    std::string file_, compiler_;
    json::Value old_;
    std::string new_;
};

}  // namespace

// Sets `hash` and `module` of each file. Scans only files that changed.
static Result<void> scan_units(const Toolchain& toolchain, const std::string& dir,
                               const std::string& build_dir, std::vector<Unit>& units) {
    ScanCache cache(path::join(dir, build_dir + "/scan.json"), toolchain.version);
    std::vector<ScanFile> changed;
    for (auto& unit : units) {
        auto text = os::read_file(path::join(dir, unit.path));
        if (!text)
            return text.error();
        // The flags may contain macros that decide what is imported.
        std::string input = *text;
        for (const auto& flag : unit.flags)
            input += "\n" + flag;
        unit.hash = sha256(input);
        if (auto entry = cache.find(unit.path, unit.hash)) {
            unit.module.provides = entry->find("provides")->string;
            for (const auto& item : entry->find("imports")->items)
                unit.module.imports.push_back(item.string);
        } else {
            changed.push_back({unit.path, unit.flags});
        }
    }
    if (changed.empty())
        return {};
    auto scanned = scan(toolchain, dir, changed, path::join(dir, build_dir + "/scan_commands.json"));
    if (!scanned)
        return scanned.error();
    std::size_t next = 0;
    for (auto& unit : units) {
        if (next < changed.size() && unit.path == changed[next].path)
            unit.module = (*scanned)[next++];
        cache.add(unit.path, unit.hash, unit.module);
    }
    return cache.save();
}

// Removes results of earlier builds that this one does not use.
static Result<void> remove_old_results(const std::string& dir, const Plan& plan) {
    std::set<std::string> used;
    for (const auto& unit : plan.units)
        used.insert(unit.result);
    const std::string results = path::join(dir, plan.directory + "/obj");
    auto files = os::list_files(results);
    if (!files)
        return files.error();
    for (const auto& file : *files)
        if (!used.contains(file.substr(0, file.rfind('.'))))
            if (auto r = os::remove_file(path::join(results, file)); !r)
                return r;
    return {};
}

// Makes the places that panics report short, and the same on every machine. In a template they
// come from a compiled module, and then the compiler makes them absolute. So every file needs
// the flags for all packages. The last one that matches wins.
static std::vector<std::string> path_flags(const std::vector<Package>& packages) {
    const std::string& root = packages.back().dir;
    std::vector<std::string> flags = {"-fmacro-prefix-map=" + root + "/="};
    for (const auto& package : packages) {
        if (package.label.empty())
            continue;
        const std::string dir = path::relative(root, package.dir);
        for (const auto& prefix : {dir, root + "/" + dir})
            flags.push_back("-fmacro-prefix-map=" + prefix + "/=" + package.label + "/");
    }
    return flags;
}

Result<std::string> build(const std::string& dir, const BuildOptions& options) {
    auto packages = load_packages(dir, options.goal, options.features);
    if (!packages)
        return packages.error();
    auto toolchain = find_toolchain();
    if (!toolchain)
        return toolchain.error();

    const Package& main_package = packages->back();
    // Tests and examples have their own directories: each build removes the results that it does
    // not use.
    const bool is_example = !options.goal.example.empty();
    std::string directory = options.goal.tests ? "test" : is_example ? "example" : "";
    if (directory.empty())
        directory = options.release ? "release" : "debug";
    else if (options.release)
        directory += "-release";
    // The profile comes from the main package; those of the dependencies do not count.
    Plan plan{"build/" + directory, options.release ? main_package.manifest.release_profile
                                                    : main_package.manifest.debug_profile};
    if (auto r = os::make_directories(path::join(dir, plan.directory)); !r)
        return r.error();
    if (is_example)
        plan.program = plan.directory + "/" + options.goal.example;
    else if (main_package.has(SourceKind::program))
        plan.program = plan.directory + "/" + main_package.manifest.name;
    for (const auto& package : *packages)
        plan.has_startup |= package.manifest.name == "sys";

    auto units = list_units(*packages);
    if (options.goal.tests) {
        plan.program = plan.directory + "/" + main_package.manifest.name + "-tests";
        const std::string file = plan.directory + "/main.cpp";
        if (auto r = os::write_file(path::join(dir, file),
                                    "// Generated by cxx\nimport test;\n\n"
                                    "int main() {\n    return test::run();\n}\n");
            !r)
            return r.error();
        units.push_back({packages->size() - 1, SourceKind::test, file});
    }
    if (auto r = scan_units(*toolchain, dir, plan.directory, units); !r)
        return r.error();
    if (auto r = check_modules(*packages, units); !r)
        return r.error();
    auto sorted = sort_units(units, dir);
    if (!sorted)
        return sorted.error();
    plan.units = *sorted;
    plan.flags = path_flags(*packages);
    std::string compiler = toolchain->version;
    for (const auto& flag : plan.flags)
        compiler += "\n" + flag;
    for (const auto& flag : toolchain->compile_flags(plan.profile))
        compiler += "\n" + flag;
    name_results(*packages, plan.units, compiler);

    const std::string ninja_file = plan.directory + "/build.ninja";
    if (auto r = os::write_file(path::join(dir, ninja_file), generate_ninja(plan, *toolchain)); !r)
        return r.error();
    std::vector<std::string> command = {toolchain->ninja, "-f", ninja_file};
    if (options.quiet)
        command.push_back("--quiet");
    auto status = os::run(command, dir, options.quiet ? os::Stdout::to_stderr : os::Stdout::inherit);
    if (!status)
        return status.error();
    if (*status != 0)
        return Error{"the build failed"};
    if (auto r = remove_old_results(dir, plan); !r)
        return r.error();
    return plan.program.empty() ? "" : path::join(dir, plan.program);
}
