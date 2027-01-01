// The settings in ~/.cxx and the index of a repository. See docs/repository.md.
export module cxx:repository;

import core;
import :error;
import :version;

export namespace cxx {

// ~/.cxx, or the directory in CXX_HOME.
Result<String> home_directory();

// The directory of the repository, from config.toml or the default one.
Result<String> repository_directory(Str home);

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
    explicit Repository(Str directory) : directory_(directory) {}

    Str directory() const { return directory_; }
    String index_file(Str name) const;
    String package_directory(Str name, const Version& version) const;

    // The published versions of a package. Empty if there are none. The entries stay valid as
    // long as the Repository.
    Result<Span<const IndexEntry>> index(Str name);

private:
    String directory_;
    Map<String, Index> loaded_;
};

}  // namespace cxx
