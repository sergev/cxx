// Packages on disk: the manifest, the source files and the dependencies.
export module cxx:package;

import core;
import :error;
import :manifest;

export namespace cxx {

enum class SourceKind : u8 {
    library,         // src/lib.cppm
    program,         // src/main.cpp
    partition,       // other .cppm
    implementation,  // other .cpp
    test,            // tests/*.cpp
    example,         // examples/*.cpp
};

struct Source {
    SourceKind kind;
    String path;  // relative to the package, such as "src/lib.cppm"
};

// Finds the source files of the package in a directory, sorted by path.
Result<Vec<Source>> find_sources(Str directory);

struct Package {
    String directory{};  // absolute
    Manifest manifest{};
    Vec<Source> sources{};
    // "core-0.1.0" for a package from a repository or from Git, where the directory has a long
    // name that says nothing. Otherwise "".
    String label{};
    // Comes from the workspace. Then other projects can use the results of its library files.
    bool is_member = false;
    Vec<String> features{};  // that are enabled, sorted

    // What its files are called in messages and panics, or "" if they have a path that is relative
    // to the main package.
    Str shown_name() const { return label.is_empty() && is_member ? manifest.name.as_str() : label.as_str(); }

    bool has(SourceKind kind) const;
};

// Looks for cxx.toml in a directory and above it. Returns the directory that has it.
Result<String> find_package_root(Str directory);

// What to build from the main package.
struct Goal {
    bool tests = false;  // the tests, or
    Str example{};       // this example, or if it is empty the program
    bool list = false;   // nothing: only find out about all packages
    bool check = false;  // no program, but all files, also tests and examples

    // Tests and examples may use [dev-dependencies].
    bool is_dev() const { return tests || !example.is_empty() || list || check; }
};

// Replaces the program of a package by its tests or by an example, or adds all of them.
Result<void> use_goal(Package& package, const Goal& goal);

// Loads the package in `directory` and everything it depends on. The requested package is the
// last.
//
// Selects the versions of packages from the repository, gets their files and updates cxx.lock.
//
// For tests and examples, this includes the packages in [dev-dependencies]. They may depend on
// the requested package. Its sources are then those of the goal instead of src/main.cpp.
//
// `features` are enabled in the requested package, besides the default ones.
Result<Vec<Package>> load_packages(Str directory, const Goal& goal = {},
                                   const Vec<String>& features = {});

}  // namespace cxx
