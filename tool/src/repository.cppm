// The settings in ~/.cxx and the index of a repository. See docs/repository.md.
export module cxx:repository;

import core;
import :error;
import text;
import :version;

export namespace cxx {

// ~/.cxx, or the directory in CXX_HOME.
Result<String> home_directory();

// The repository that is used if config.toml does not name one.
constexpr Str default_repository = "https://cxxpkgs.github.io";

// Where the repository is, from config.toml or the default: an absolute path, or an address such as
// "https://example.com" without a `/` at the end.
Result<String> repository_location(Str home);

struct NamedRequirement {
    String name;
    Version minimum;
};

// One published version of a package.
struct IndexEntry {
    Version version{};
    String checksum{};
    bool yanked = false;
    Vec<NamedRequirement> dependencies{};
    Vec<NamedRequirement> macos_dependencies{};
    Vec<NamedRequirement> linux_dependencies{};
};

// All versions of a package, from the lowest to the highest.
using Index = Vec<IndexEntry>;

Result<Index> parse_index(Str text, Str file);
String format_index(const Index& index);
// Reads an index. Empty if there is no such file.
Result<Index> load_index(Str file);

class Repository {
public:
    // `home` is for copies of files from a server.
    explicit Repository(Str location, Str home = "") : location_(location), home_(home) {}

    Str location() const { return location_; }
    bool is_remote() const { return text::contains(location_, "://"); }

    // Only for a local repository.
    String index_file(Str name) const;
    String package_directory(Str name, const Version& version) const;

    struct Wanted {
        String name;
        Option<Version> locked;  // the version in cxx.lock, if that is the only one that matters
        String checksum;         // and its checksum
    };
    // Loads the indexes of several packages. Does not ask the server if an older copy of an index
    // has the locked version, or if it was asked before.
    Result<void> load(const Vec<Wanted>& packages);

    // The published versions of a package. Empty if there are none. Loads them if necessary. The
    // entries stay valid as long as the Repository.
    Result<Span<const IndexEntry>> index(Str name);

private:
    struct Loaded {
        Index index;
        bool is_current;  // not an older copy
    };
    Result<void> load_remote(const Vec<Wanted>& packages);
    void store(Str name, Index index, bool is_current);

    String location_, home_;
    Map<String, Loaded> loaded_{};
    Vec<Index> replaced_{};      // somebody may still use them
    bool is_unavailable_ = false;  // the server did not answer
};

}  // namespace cxx
