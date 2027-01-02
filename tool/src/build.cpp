module cxx;

import core;
import collections;
import crypto;
import algo;
import env;
import fmt;
import fs;
import json;
import text;

namespace cxx {

// Results of the last scan. They stay valid while the file and the compiler are the same.
class ScanCache {
public:
    ScanCache(Str file, Str compiler) : file_(file), compiler_(compiler) {
        auto text = os::read_text(file_);
        if (!text)
            return;
        auto root = json::parse(*text);
        if (!root)
            return;
        for (json::Value& member : root->members) {
            if (member.key == "compiler" && member.string != compiler_)
                return;
            if (member.key == "files")
                for (json::Value& file : member.members) {
                    String path = file.key.clone();
                    old_.insert(core::move(path), core::move(file));
                }
        }
    }

    // What the file with this hash provides and imports, if it was scanned.
    Option<ModuleInfo> find(Str path, Str hash) const {
        auto entry = old_.find(path);
        if (!entry)
            return core::none;
        auto old_hash = entry->find("hash"), provides = entry->find("provides"),
             imports = entry->find("imports");
        if (!old_hash || old_hash->string != hash || !provides || !imports)
            return core::none;
        ModuleInfo result{provides->string.clone()};
        for (const json::Value& item : imports->items)
            result.imports.push(item.string.clone());
        return result;
    }

    void add(Str path, Str hash, const ModuleInfo& module_info) {
        using json::quote;
        fmt::append(new_, "{}\n{}: {{\"hash\": \"{}\", \"provides\": {}, \"imports\": [{}]}}",
                    new_.is_empty() ? Str() : Str(","), quote(path), hash,
                    quote(module_info.provides),
                    text::join(algo::map(module_info.imports, [](Str i) { return quote(i); }), ", "));
    }

    Result<void> save() const {
        return os::write_file(file_, fmt::format("{{\"compiler\": {}, \"files\": {{{}\n}}}}\n",
                                                 json::quote(compiler_), new_));
    }

private:
    String file_, compiler_;
    Map<String, json::Value> old_{};
    String new_{};
};

// Sets `hash` and `module` of each file. Scans only files that changed.
static Result<void> scan_units(const Toolchain& toolchain, Str directory, Str build_directory,
                               Vec<Unit>& units) {
    String results = fs::join(directory, build_directory);
    ScanCache cache(fs::join(results, "scan.json"), toolchain.version);
    Vec<ScanFile> changed;
    Vec<usize> changed_units;
    for (auto [i, unit] : algo::enumerate(units)) {
        auto contents = os::read_bytes(fs::join(directory, unit.path));
        if (!contents)
            return contents.error();
        // The flags may contain macros that decide what is imported.
        crypto::Hasher hasher;
        hasher.add(*contents);
        for (Str flag : unit.flags)
            hasher.add("\n").add(flag);
        unit.hash = hex_of(hasher.finish());
        if (auto known = cache.find(unit.path, unit.hash)) {
            unit.module = *core::move(known);
        } else {
            changed.push({unit.path, unit.flags});
            changed_units.push(i);
        }
    }
    if (changed.is_empty())
        return {};
    auto scanned = scan(toolchain, directory, changed, fs::join(results, "scan_commands.json"));
    if (!scanned)
        return scanned.error();
    for (auto [i, module_info] : algo::zip(changed_units, *scanned))
        units[i].module = core::move(module_info);
    for (const Unit& unit : units)
        cache.add(unit.path, unit.hash, unit.module);
    return cache.save();
}

// Removes results of earlier builds that this one does not use. Leaves those of the package `shared`
// alone: other projects may use them. Also leaves those of other examples, which have the same
// directory, so that they need not be compiled again after each other.
static Result<void> remove_old_results(Str directory, const Plan& plan, Str shared,
                                       const BuildOptions& options) {
    Vec<String> others;
    if (!options.goal.example.is_empty()) {
        auto entries = os::list_directory(fs::join(directory, "examples"));
        if (!entries)
            return entries.error();
        for (const fs::Entry& entry : *entries)
            if (Str name = fs::stem(entry.name); name != options.goal.example)
                others.emplace(name);
    }
    Set<Str> used;
    for (const Unit& unit : plan.units)
        if (unit.place.is_empty())
            used.insert(unit.result);
    String results = fmt::format("{}/{}/obj", directory, plan.directory);
    auto files = os::list_files(results);
    if (!files)
        return files.error();
    for (Str file : *files) {
        if (!shared.is_empty() && text::starts_with(file, text::concat(shared, "/")))
            continue;
        // "<package>/<name>-<hash>"
        auto end = text::last_position_of(file, "-");
        if (end && algo::contains(others, fs::file_name(file.slice(0, *end))))
            continue;
        auto point = text::last_position_of(file, ".");
        if (!used.contains(file.slice(0, point.value_or(file.size()))))
            if (auto r = os::remove_file(fs::join(results, file)); !r)
                return r;
    }
    return {};
}

// For editors. One file for all kinds of builds, where clangd looks for it.
static Result<void> write_database(Str directory, const Plan& plan, const Toolchain& toolchain) {
    auto lock = os::lock_file(fs::join(directory, "build/.lock"));
    if (!lock)
        return lock.error();
    String file = fs::join(directory, "build/compile_commands.json");
    auto old = os::read_text(file);
    Str old_text = old ? old->as_str() : Str();
    String text = generate_database(plan, toolchain, directory, old_text);
    if (text == old_text)
        return {};
    return os::write_file(file, text);
}

static String add_sanitizers(String name, const BuildOptions& options) {
    for (Str sanitizer : options.sanitizers)
        fmt::append(name, "-{}", sanitizer);
    return name;
}

// For programs, and for the library files of workspace members.
static String program_directory(const BuildOptions& options) {
    return add_sanitizers(String(options.release ? Str("build/release") : Str("build/debug")), options);
}

// Tests and examples have their own directories: each build removes the results that it does not
// use.
static String directory_name(const BuildOptions& options) {
    Str kind = options.goal.check                 ? Str("check")
               : options.goal.tests               ? Str("test")
               : !options.goal.example.is_empty() ? Str("example")
                                                  : Str();
    if (kind.is_empty())
        return program_directory(options);
    return add_sanitizers(fmt::format("build/{}{}", kind, options.release ? Str("-release") : Str()),
                          options);
}

static Result<void> check_sanitizers(const Vec<String>& sanitizers, const Vec<Package>& packages) {
    for (Str name : sanitizers)
        if (!os::is_macos && name != "undefined")
            return Error(fmt::format("the sanitizer '{}' does not work on Linux", name), "", 0,
                         "it needs libc, which programs do not have there; 'undefined' works");
    if (algo::contains(sanitizers, Str("address")))
        for (const Package& package : packages)
            if (package.manifest.name == "alloc" &&
                *parse_version(package.manifest.version, 3) < Version{0, 1, 1})
                warn("mistakes with memory from the heap are not found",
                     "this needs at least 'alloc' 0.1.1; 'cxx add alloc' asks for a newer one");
    return {};
}

Result<String> build(Str directory, const BuildOptions& options) {
    auto packages = load_packages(directory, options.goal, options.features);
    if (!packages)
        return packages.error();
    auto toolchain = find_toolchain();
    if (!toolchain)
        return toolchain.error();

    if (auto r = check_sanitizers(options.sanitizers, *packages); !r)
        return r.error();

    // The profile comes from the main package; those of the dependencies do not count.
    const Package& main_package = *packages->last();
    const Manifest& manifest = main_package.manifest;
    Plan plan{.directory = directory_name(options),
              .profile = options.release ? manifest.release_profile : manifest.debug_profile};
    if (auto r = os::make_directories(fs::join(directory, plan.directory)); !r)
        return r.error();
    // Until the end of this function. Whoever started another build gets the same results later.
    Vec<fs::File> own_lock;
    if (auto lock = os::lock_file(fs::join(fs::join(directory, plan.directory), ".lock"), plan.directory); lock)
        own_lock.push(*core::move(lock));
    else
        return lock.error();
    if (options.goal.check)
        plan.only_checks = true;
    else if (!options.goal.example.is_empty())
        plan.program = fs::join(plan.directory, options.goal.example);
    else if (options.goal.tests)
        plan.program = fmt::format("{}/{}-tests", plan.directory, manifest.name);
    else if (main_package.has(SourceKind::program))
        plan.program = fs::join(plan.directory, manifest.name);
    plan.has_startup = algo::any(*packages, [](const Package& p) { return p.manifest.name == "sys"; });

    auto units = list_units(*packages);
    if (options.goal.tests) {
        String file = fs::join(plan.directory, "main.cpp");
        if (auto r = os::write_file(fs::join(directory, file),
                                    "// Generated by cxx\nimport test;\n\n"
                                    "int main() {\n    return test::run();\n}\n");
            !r)
            return r.error();
        units.push({.package = packages->size() - 1, .kind = SourceKind::test, .path = core::move(file)});
    }
    if (auto r = scan_units(*toolchain, directory, plan.directory, units); !r)
        return r.error();
    if (auto r = check_modules(*packages, units); !r)
        return r.error();
    auto sorted = sort_units(core::move(units), directory);
    if (!sorted)
        return sorted.error();
    plan.units = *core::move(sorted);
    plan.link_flags = sanitizer_flags(options.sanitizers);
    plan.flags = plan.link_flags.clone();
    set_path_flags(*packages, plan.units);
    String compiler = text::concat(toolchain->version, "\n", text::join(plan.flags, "\n"), "\n",
                                   text::join(toolchain->compile_flags(plan.profile), "\n"));
    // The compiler looks at it too.
    if (auto target = env::variable("MACOSX_DEPLOYMENT_TARGET"); target && os::is_macos)
        fmt::append(compiler, "\n{}", *target);
    name_results(*packages, plan.units, compiler);

    String shared_directory = program_directory(options);
    SharedResults shared(*packages, plan.units, shared_directory);
    // Whether other projects find results in the directory of this build.
    bool has_shared = main_package.is_member && plan.directory == shared_directory;
    if (!options.goal.check)
        shared.find();
    if (!shared.are_ready()) {
        // All locks are taken in the same order, also this one.
        if (has_shared)
            own_lock.clear();
        if (auto r = shared.lock(has_shared ? plan.directory.as_str() : Str()); !r)
            return r.error();
    }

    String ninja_file = fs::join(plan.directory, "build.ninja");
    if (auto r = os::write_file(fs::join(directory, ninja_file), generate_ninja(plan, *toolchain)); !r)
        return r.error();
    auto arguments = strings({"-f", ninja_file});
    if (options.quiet)
        append(arguments, {"--quiet"});
    if (options.goal.check)
        append(arguments, {"-k", "0"});  // show the errors in all files
    auto status = os::run(toolchain->ninja, arguments, directory,
                          options.quiet ? os::Stdout::to_stderr : os::Stdout::inherit);
    if (!status)
        return status.error();
    if (auto r = shared.finish(); !r)
        return r.error();
    // After a failure the old results stay, and the editor can use them.
    if (*status == 0)
        if (auto r = remove_old_results(directory, plan, has_shared ? manifest.name.as_str() : Str(), options);
            !r)
            return r.error();
    if (options.sanitizers.is_empty())
        if (auto r = write_database(directory, plan, *toolchain); !r)
            return r.error();
    if (*status != 0)
        return Error(options.goal.check ? Str("the check failed") : Str("the build failed"));
    return plan.program.is_empty() ? String() : fs::join(directory, plan.program);
}

Result<void> clean(Str directory) {
    String results = fs::join(directory, "build");
    if (!fs::is_directory(results))
        return {};
    auto entries = os::list_directory(results);
    if (!entries)
        return entries.error();
    Vec<fs::File> locks;
    for (const fs::Entry& entry : *entries) {
        String file = fs::join(fs::join(results, entry.name), ".lock");
        if (!fs::exists(file))
            continue;
        auto lock = os::lock_file(file, fs::join("build", entry.name));
        if (!lock)
            return lock.error();
        locks.push(*core::move(lock));
    }
    return os::remove_tree(results);
}

}  // namespace cxx
