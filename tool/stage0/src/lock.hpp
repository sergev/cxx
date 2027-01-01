// cxx.lock: the selected versions. See docs/repository.md.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "result.hpp"
#include "version.hpp"

struct LockedPackage {
    std::string name{};
    Version version{};
    std::string checksum{};  // of a package from the repository
    std::string git{};       // or these three, for one from Git
    std::string tag{};
    std::string commit{};
};

struct Lock {
    std::vector<std::string> requirements{};  // "io 0.1.0", sorted
    std::vector<LockedPackage> packages{};    // sorted by name
};

Result<Lock> parse_lock(std::string_view text, const std::string& file);
std::string format_lock(const Lock& lock);
