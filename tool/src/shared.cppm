// Results that several projects share. The library files of a workspace member are compiled only
// once, into the directory `build` of the member, and not again for each package that uses it.
export module cxx:shared;

import core;
import fs;
import :error;
import :package;
import :units;

export namespace cxx {

// The shared results of one build. `directory` is where each member has them: "build/debug".
class SharedResults {
public:
    SharedResults(const Vec<Package>& packages, Vec<Unit>& units, Str directory)
        : packages_(packages), units_(units), directory_(directory) {}

    // Sets `place` and `is_done` of each file whose results can be shared. `units` must be sorted
    // and have names. The others stay as they are, also if the directory of a member cannot be
    // written.
    void find();

    // Whether all shared results are there and known to be in use, so that no lock is needed.
    bool are_ready() const;

    // Waits for other builds that make what is missing here, and keeps them away from the results
    // that this one makes. Removes results that may be incomplete. `own` is the directory of the build itself: if it may be one of those
    // with shared results, the caller must not have its lock.
    Result<void> lock(Str own = "");

    // For the end of the build, also if it has failed. Marks what was made, and removes what nobody has
    // used for a month.
    Result<void> finish();

private:
    void look();
    // Whether something has to be done about the results of this file.
    bool is_ready(usize index) const;

    const Vec<Package>& packages_;
    Vec<Unit>& units_;
    Str directory_;
    Vec<fs::File> locks_{};
    Vec<bool> is_marked_{};  // whether the use of the results of each file was written down lately
    Vec<usize> locked_{};  // the packages that belong to the locks
};

}  // namespace cxx
