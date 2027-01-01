// The settings in ~/.cxx and the index of a repository. See docs/repository.md.
#pragma once

#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "result.hpp"
#include "version.hpp"

// ~/.cxx, or the directory in CXX_HOME.
Result<std::string> home_directory();

// The directory of the repository, from config.toml or the default one.
Result<std::string> repository_directory(const std::string& home);

struct NamedRequirement {
    std::string name;
    Version minimum;
};

// One published version of a package.
struct IndexEntry {
    Version version{};
    std::string checksum{};
    bool yanked = false;
    std::vector<NamedRequirement> dependencies{};
    std::vector<NamedRequirement> macos_dependencies{};
    std::vector<NamedRequirement> linux_dependencies{};
};

// All versions of a package, from the lowest to the highest.
using Index = std::vector<IndexEntry>;

Result<Index> parse_index(std::string_view text, const std::string& file);
std::string format_index(const Index& index);

class Repository {
public:
    explicit Repository(std::string dir) : dir_(std::move(dir)) {}

    const std::string& dir() const { return dir_; }
    std::string index_file(const std::string& name) const;
    std::string package_dir(const std::string& name, const Version& version) const;

    // The published versions of a package. Empty if there are none. The pointer stays valid as
    // long as the Repository.
    Result<const Index*> index(const std::string& name);

private:
    std::string dir_;
    std::map<std::string, Index> loaded_;
};
