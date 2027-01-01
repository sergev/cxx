#include "build.hpp"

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
                               std::vector<Unit>& units) {
    ScanCache cache(path::join(dir, "build/scan.json"), toolchain.version);
    std::vector<std::string> changed;
    for (auto& unit : units) {
        auto text = os::read_file(path::join(dir, unit.path));
        if (!text)
            return text.error();
        unit.hash = sha256(*text);
        if (auto entry = cache.find(unit.path, unit.hash)) {
            unit.module.provides = entry->find("provides")->string;
            for (const auto& item : entry->find("imports")->items)
                unit.module.imports.push_back(item.string);
        } else {
            changed.push_back(unit.path);
        }
    }
    if (changed.empty())
        return {};
    auto scanned = scan(toolchain, dir, changed, path::join(dir, "build/scan_commands.json"));
    if (!scanned)
        return scanned.error();
    std::size_t next = 0;
    for (auto& unit : units) {
        if (next < changed.size() && unit.path == changed[next])
            unit.module = (*scanned)[next++];
        cache.add(unit.path, unit.hash, unit.module);
    }
    return cache.save();
}

Result<std::string> build(const std::string& dir, const BuildOptions& options) {
    auto packages = load_packages(dir);
    if (!packages)
        return packages.error();
    auto toolchain = find_toolchain();
    if (!toolchain)
        return toolchain.error();

    const Package& main_package = packages->back();
    Plan plan{options.release ? "build/release" : "build/debug", options.release};
    if (auto r = os::make_directories(path::join(dir, plan.directory)); !r)
        return r.error();
    if (main_package.has(SourceKind::program))
        plan.program = plan.directory + "/" + main_package.manifest.name;

    auto units = list_units(*packages);
    if (auto r = scan_units(*toolchain, dir, units); !r)
        return r.error();
    if (auto r = check_modules(*packages, units); !r)
        return r.error();
    auto sorted = sort_units(units, dir);
    if (!sorted)
        return sorted.error();
    plan.units = *sorted;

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
    return plan.program.empty() ? "" : path::join(dir, plan.program);
}
