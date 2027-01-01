// Chooses the versions of packages from a repository, by minimal version selection. The rules
// are in docs/repository.md.
export module cxx:select;

import core;
import :error;
import :repository;
import :version;

export namespace cxx {

struct Requirement {
    String name{};
    Version minimum{};
    String by{};    // who needs it, for messages: "app" or "io 0.1.0"
    String file{};  // the manifest with the requirement, if there is one
    i32 line = 0;

    Requirement clone() const {
        return {name.clone(), minimum, by.clone(), file.clone(), line};
    }
};

struct Selected {
    String name;
    const IndexEntry* entry;  // as long as the Repository
};

struct LockedVersion {
    Version version;
    String checksum;
};
using LockedVersions = Map<String, LockedVersion>;

// Versions that are compatible with each other. Within a group, the highest one wins.
struct VersionGroup {
    String name;
    i32 major, minor;  // `minor` is 0 if it does not matter
    friend bool operator==(const VersionGroup&, const VersionGroup&) = default;
};
inline void hash_to(core::Hasher& hasher, const VersionGroup& g) {
    hasher.add(g.name).add(g.major).add(g.minor);
}

class Selector {
public:
    // If `keep` is true, locked versions are used wherever a requirement accepts them.
    // Otherwise they only make yanked versions acceptable. Both must outlive this object.
    Selector(Repository& repository, const LockedVersions& locked, bool keep)
        : repository_(repository), locked_(locked), keep_(keep) {}

    // Returns true if a local package takes the place of the required one. It may call `add`.
    using Local = core::FunctionRef<Result<bool>(const Requirement& requirement)>;

    void add(Requirement requirement) { roots_.push(core::move(requirement)); }

    // Returns one version of each package that is needed, sorted by name.
    Result<Vec<Selected>> run(Local local);

private:
    Result<const IndexEntry*> find(const Requirement& requirement);
    Result<void> visit_all(Local local);

    Repository& repository_;
    const LockedVersions& locked_;
    bool keep_;
    Vec<Requirement> roots_;
    Map<VersionGroup, const IndexEntry*> chosen_;
};

}  // namespace cxx
