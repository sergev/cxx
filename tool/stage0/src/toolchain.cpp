#include "toolchain.hpp"

#include <optional>

#include "os.hpp"
#include "path.hpp"

static constexpr int min_clang = 23;
static constexpr int min_ninja_minor = 11;  // of version 1

static int leading_number(std::string_view text) {
    int number = 0;
    for (char c : text) {
        if (c < '0' || c > '9' || number > 100000)
            break;
        number = number * 10 + (c - '0');
    }
    return number;
}

int clang_major_version(std::string_view text) {
    constexpr std::string_view marker = "clang version ";
    auto pos = text.find(marker);
    if (pos == text.npos || text.starts_with("Apple"))
        return 0;
    return leading_number(text.substr(pos + marker.size()));
}

bool version_at_least(std::string_view version, int major, int minor) {
    int found = leading_number(version);
    auto dot = version.find('.');
    int found_minor = dot == version.npos ? 0 : leading_number(version.substr(dot + 1));
    return found > major || (found == major && found_minor >= minor);
}

static std::string first_line(const std::string& text) {
    return text.substr(0, text.find('\n'));
}

static std::string install_note() {
    return os::is_macos ? "'brew install llvm ninja' installs everything that is needed"
                        : "docs/toolchain.md explains how to install LLVM and Ninja";
}

// Directories that may contain LLVM, in the order of preference.
static std::vector<std::string> candidates() {
    std::vector<std::string> dirs;
    if (auto chosen = os::variable("CXX_LLVM"))
        return {*chosen};
    std::string suffix = "-" + std::to_string(min_clang);
    for (const auto& name : {"clang++" + suffix, std::string("clang++")})
        if (auto program = os::find_program(name))
            // The other programs are next to the real file, not next to a link to it.
            if (auto real = os::real_path(*program))
                dirs.push_back(path::parent(*real));
    for (auto dir : {"/opt/homebrew/opt/llvm/bin", "/usr/local/opt/llvm/bin"})
        dirs.push_back(dir);
    dirs.push_back("/usr/lib/llvm" + suffix + "/bin");
    return dirs;
}

Result<Toolchain> find_toolchain() {
    Toolchain result;
    std::string problem = "Clang is not found";
    bool first = true;
    for (const auto& dir : candidates()) {
        std::string clang = path::join(dir, "clang++");
        if (!os::is_executable(clang))
            continue;
        auto output = os::capture({clang, "--version"});
        if (!output)
            return output.error();
        std::string version = first_line(output->out);

        std::string reason;
        int major = clang_major_version(version);
        if (major == 0)
            reason = "'" + clang + "' is not upstream Clang: " + version;
        else if (major < min_clang)
            reason = "'" + clang + "' is version " + std::to_string(major) + ", but " +
                     std::to_string(min_clang) + " or later is needed";
        else if (!os::is_executable(path::join(dir, "clang-scan-deps")))
            reason = "there is no clang-scan-deps next to '" + clang + "'";
        else if (!os::is_macos && !os::is_executable(path::join(dir, "ld.lld")))
            reason = "there is no ld.lld next to '" + clang + "'";
        if (!reason.empty()) {
            // The first one is what the user would expect to be used.
            if (first)
                problem = reason;
            first = false;
            continue;
        }
        result.clang = clang;
        result.scan_deps = path::join(dir, "clang-scan-deps");
        result.version = version;
        break;
    }
    if (result.clang.empty()) {
        if (auto chosen = os::variable("CXX_LLVM"))
            return Error{problem, "", 0, "CXX_LLVM is set to '" + *chosen + "'"};
        return Error{problem, "", 0, install_note()};
    }

    auto ninja = os::find_program("ninja");
    if (!ninja)
        return Error{"Ninja is not found", "", 0, install_note()};
    auto ninja_version = os::capture({*ninja, "--version"});
    if (!ninja_version)
        return ninja_version.error();
    if (!version_at_least(ninja_version->out, 1, min_ninja_minor))
        return Error{"'" + *ninja + "' is version " + first_line(ninja_version->out) + ", but 1." +
                         std::to_string(min_ninja_minor) + " or later is needed",
                     "", 0, install_note()};
    result.ninja = *ninja;

    if (os::is_macos) {
        if (auto sdk = os::variable("SDKROOT")) {
            result.sdk = *sdk;
        } else {
            auto output = os::capture({"/usr/bin/xcrun", "--show-sdk-path"});
            if (!output || output->status != 0)
                return Error{"the macOS SDK is not found", "", 0,
                             "'xcode-select --install' installs it"};
            result.sdk = first_line(output->out);
        }
    }
    return result;
}

std::vector<std::string> Toolchain::compile_flags(const Profile& profile) const {
    std::vector<std::string> flags = {"--no-default-config", "-std=c++23",  "-nostdinc",
                                      "-fno-exceptions",     "-fno-rtti",   "-fno-math-errno"};
    if (os::is_macos)
        flags.insert(flags.end(), {"-isysroot", sdk});
    else if (os::is_arm64)
        flags.push_back("-mno-outline-atomics");
    flags.push_back("-O" + std::to_string(profile.opt_level));
    if (profile.debug)
        flags.push_back("-g");
    return flags;
}

std::vector<std::string> Toolchain::link_flags(bool has_startup) const {
    if (os::is_macos)
        return {"--no-default-config", "-isysroot", sdk, "-nostdlib++"};
    if (has_startup)
        return {"--no-default-config", "-fuse-ld=lld", "-static", "-nostdlib"};
    return {"--no-default-config", "-fuse-ld=lld", "-nostdlib++"};
}
