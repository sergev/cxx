// Chooses the versions of packages from a repository, by minimal version selection. The rules
// are in docs/repository.md.
#pragma once

#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "repository.hpp"
#include "result.hpp"
#include "version.hpp"

struct Requirement {
    std::string name;
    Version minimum;
    std::string by;      // who needs it, for messages: "app" or "io 0.1.0"
    std::string file{};  // the manifest with the requirement, if there is one
    int line = 0;
};

struct Selected {
    std::string name;
    IndexEntry entry;
};

struct LockedVersion {
    Version version;
    std::string checksum;
};
using LockedVersions = std::map<std::string, LockedVersion>;

class Selector {
public:
    // If `keep` is true, locked versions are used wherever a requirement accepts them.
    // Otherwise they only make yanked versions acceptable.
    Selector(Repository& repository, LockedVersions locked, bool keep)
        : repository_(repository), locked_(std::move(locked)), keep_(keep) {}

    // Returns true if a local package takes the place of the required one. It may call `add`.
    using Local = std::function<Result<bool>(const Requirement& requirement)>;

    void add(const Requirement& requirement) { roots_.push_back(requirement); }

    // Returns one version of each package that is needed, sorted by name.
    Result<std::vector<Selected>> run(const Local& local);

private:
    // Versions that are compatible with each other. Within a group, the highest one wins.
    using Group = std::pair<std::string, std::pair<int, int>>;
    static Group group_of(const std::string& name, const Version& version);

    Result<const IndexEntry*> find(const Requirement& requirement);

    Repository& repository_;
    LockedVersions locked_;
    bool keep_;
    std::vector<Requirement> roots_;
    std::map<Group, const IndexEntry*> chosen_;
};
