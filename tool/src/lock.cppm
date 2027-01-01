// cxx.lock: the selected versions. See docs/repository.md.
export module cxx:lock;

import core;
import :error;
import :version;

export namespace cxx {

struct LockedPackage {
    String name{};
    Version version{};
    String checksum{};  // of a package from the repository
    String git{};       // or these three, for one from Git
    String tag{};
    String commit{};
};

struct Lock {
    Vec<String> requirements{};     // "io 0.1.0", sorted
    Vec<LockedPackage> packages{};  // sorted by name
};

Result<Lock> parse_lock(Str text, Str file);
String format_lock(const Lock& lock);

}  // namespace cxx
