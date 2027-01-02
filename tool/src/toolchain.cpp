module cxx;

import core;
import collections;
import env;
import fmt;
import fs;
import process;
import text;

namespace cxx {

static constexpr i32 min_clang = 21;
static constexpr i32 preferred_clang = 23;  // used even if `clang++` is another version
static constexpr i32 min_ninja_minor = 11;  // of version 1

// The number at the start of a text. 0 if there is none.
static i32 leading_number(Str text) {
    usize size = 0;
    while (size < text.size() && text[size] >= '0' && text[size] <= '9')
        size++;
    auto number = text::parse<i32>(text.slice(0, size));
    return number ? *number : 0;
}

i32 clang_major_version(Str text) {
    auto halves = text::split_once(text, "clang version ");
    if (!halves || text::starts_with(text, "Apple"))
        return 0;
    return leading_number(halves->after);
}

bool version_at_least(Str version, i32 major, i32 minor) {
    i32 found = leading_number(version);
    auto halves = text::split_once(version, ".");
    i32 found_minor = halves ? leading_number(halves->after) : 0;
    return found > major || (found == major && found_minor >= minor);
}

static Str first_line(Str text) {
    auto halves = text::split_once(text, "\n");
    return halves ? halves->before : text;
}

static constexpr Str install_note =
    os::is_macos ? Str("'brew install llvm ninja' installs everything that is needed")
                 : Str("docs/toolchain.md explains how to install LLVM and Ninja");

// Directories that may contain LLVM, in the order of preference.
static Vec<String> candidates() {
    if (auto chosen = env::variable("CXX_LLVM"))
        return strings({*chosen});
    Vec<String> directories;
    auto names = strings({fmt::format("clang++-{}", preferred_clang), "clang++"});
    for (i32 version = preferred_clang - 1; version >= min_clang; version--)
        names.push(fmt::format("clang++-{}", version));
    for (Str name : names)
        if (auto program = process::find_program(name))
            // The other programs are next to the real file, not next to a link to it.
            if (auto real = os::real_path(*program))
                directories.emplace(*fs::parent(*real));
    append(directories, {"/opt/homebrew/opt/llvm/bin", "/usr/local/opt/llvm/bin"});
    for (i32 version = preferred_clang; version >= min_clang; version--)
        directories.push(fmt::format("/usr/lib/llvm-{}/bin", version));
    return directories;
}

// Why the compiler with this version cannot be used, or "" if it can.
static String find_problem(Str directory, Str clang, Str version) {
    i32 major = clang_major_version(version);
    if (major == 0)
        return fmt::format("'{}' is not upstream Clang: {}", clang, version);
    if (major < min_clang)
        return fmt::format("'{}' is version {}, but {} or later is needed", clang, major, min_clang);
    if (!os::is_executable(fs::join(directory, "clang-scan-deps")))
        return fmt::format("there is no clang-scan-deps next to '{}'", clang);
    if (!os::is_macos && !os::is_executable(fs::join(directory, "ld.lld")))
        return fmt::format("there is no ld.lld next to '{}'", clang);
    return {};
}

static Result<void> find_clang(Toolchain& result) {
    String problem;
    for (Str directory : candidates()) {
        String clang = fs::join(directory, "clang++");
        if (!os::is_executable(clang))
            continue;
        auto output = os::capture(clang, strings({"--version"}));
        if (!output)
            return output.error();
        Str version = first_line(output->out);
        String reason = find_problem(directory, clang, version);
        if (reason.is_empty()) {
            result.clang = core::move(clang);
            result.scan_deps = fs::join(directory, "clang-scan-deps");
            result.version = String(version);
            return {};
        }
        // The first one is what the user would expect to be used.
        if (problem.is_empty())
            problem = core::move(reason);
    }
    if (problem.is_empty())
        problem = String("Clang is not found");
    if (auto chosen = env::variable("CXX_LLVM"))
        return Error(problem.as_str(), "", 0, fmt::format("CXX_LLVM is set to '{}'", *chosen));
    return Error(problem.as_str(), "", 0, install_note);
}

Result<Toolchain> find_toolchain() {
    Toolchain result;
    if (auto r = find_clang(result); !r)
        return r.error();

    auto ninja = process::find_program("ninja");
    if (!ninja)
        return Error("Ninja is not found", "", 0, install_note);
    auto version = os::capture(*ninja, strings({"--version"}));
    if (!version)
        return version.error();
    if (!version_at_least(version->out, 1, min_ninja_minor))
        return Error(fmt::format("'{}' is version {}, but 1.{} or later is needed", *ninja,
                                 first_line(version->out), min_ninja_minor),
                     "", 0, install_note);
    result.ninja = *core::move(ninja);

    if (os::is_macos) {
        if (auto sdk = env::variable("SDKROOT")) {
            result.sdk = String(*sdk);
        } else {
            auto output = os::capture("/usr/bin/xcrun", strings({"--show-sdk-path"}));
            if (!output || output->status != 0)
                return Error("the macOS SDK is not found", "", 0,
                             "'xcode-select --install' installs it");
            result.sdk = String(first_line(output->out));
        }
    }
    return result;
}

Vec<String> Toolchain::compile_flags(const Profile& profile) const {
    auto flags = strings({"--no-default-config", "-std=c++23", "-nostdinc", "-fno-exceptions",
                          "-fno-rtti", "-fno-math-errno",
                          // The default since Clang 22; docs/toolchain.md.
                          "-fmodules-reduced-bmi"});
    if (os::is_macos)
        append(flags, {"-isysroot", sdk});
    else if (os::is_arm64)
        append(flags, {"-mno-outline-atomics"});
    flags.push(fmt::format("-O{}", profile.opt_level));
    if (profile.debug)
        append(flags, {"-g"});
    return flags;
}

Vec<String> Toolchain::link_flags(bool has_startup) const {
    if (os::is_macos)
        // If a program exports its `operator new`, the system replaces that of its own libraries
        // at every start, which takes longer than the rest of the start.
        return strings({"--no-default-config", "-isysroot", sdk, "-nostdlib++",
                        "-Wl,-no_exported_symbols"});
    if (has_startup)
        return strings({"--no-default-config", "-fuse-ld=lld", "-static", "-nostdlib"});
    return strings({"--no-default-config", "-fuse-ld=lld", "-nostdlib++"});
}

Vec<String> sanitizer_flags(const Vec<String>& sanitizers) {
    if (sanitizers.is_empty())
        return {};
    auto flags = strings({text::concat("-fsanitize=", text::join(sanitizers, ",")),
                          "-fno-omit-frame-pointer", "-fno-sanitize-recover=undefined"});
    // What writes the messages needs libc.
    if (!os::is_macos)
        append(flags, {"-fsanitize-trap=undefined"});
    return flags;
}

}  // namespace cxx
