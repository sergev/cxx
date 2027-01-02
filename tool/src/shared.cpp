module cxx;

import core;
import algo;
import collections;
import env;
import fmt;
import fs;
import text;
import time;

namespace cxx {

// A result that is not used for so long is removed.
static constexpr time::Duration life_time = time::hours(30 * 24);
// So often the use is written down.
static constexpr time::Duration mark_interval = time::hours(24);

// The empty file which says that the results with this name are complete. Its time says when they
// were used. Without it they may come from a build that was interrupted.
static String marker(Str place, Str result) { return fmt::format("{}/{}.done", place, result); }

// Nothing if there is no such file. 0 if its time is in the future.
static Option<time::Duration> age(Str file) {
    auto data = fs::metadata(file);
    if (!data)
        return core::none;
    return core::max(time::Timestamp::now() - data->modified, time::Duration());
}

static String result_file(const Unit& unit, Str ending) {
    return fmt::format("{}/{}{}", unit.place, unit.result, ending);
}

static bool has_results(const Unit& unit) {
    return fs::exists(result_file(unit, ".o")) &&
           (unit.module.provides.is_empty() || fs::exists(result_file(unit, ".pcm")));
}

// Whether we can have results there.
static bool is_writable(Str directory) {
    return fs::make_directories(directory) && fs::File::open_append(fs::join(directory, ".lock"));
}

void SharedResults::find() {
    if (env::variable("CXX_SHARED") == "0")
        return;
    Vec<String> places;
    for (const Package& package : packages_) {
        String results = fs::join(package.directory, directory_);
        places.push(package.is_member && is_writable(results) ? fs::join(results, "obj") : String());
    }
    for (Unit& unit : units_)
        // What it imports must be shared too, because the compiler gets the path.
        if (unit.is_portable &&
            algo::all(unit.dependencies, [&](usize i) { return !units_[i].place.is_empty(); }))
            unit.place = places[unit.package].clone();
    look();
}

void SharedResults::look() {
    is_marked_ = Vec<bool>::filled(units_.size(), false);
    for (auto [i, unit] : algo::enumerate(units_)) {
        if (unit.place.is_empty())
            continue;
        auto used = age(marker(unit.place, unit.result));
        unit.is_done = used && has_results(unit);
        is_marked_[i] = unit.is_done && *used < mark_interval;
    }
}

bool SharedResults::is_ready(usize index) const {
    return units_[index].place.is_empty() || is_marked_[index];
}

bool SharedResults::are_ready() const {
    return algo::all(algo::numbers(units_.size()), [&](usize i) { return is_ready(i); });
}

Result<void> SharedResults::lock(Str own) {
    struct Wanted {
        String directory;
        usize package;
    };
    Vec<Wanted> wanted;
    auto is_needed = [&](usize package) {
        return (!own.is_empty() && package == packages_.size() - 1) ||
               algo::any(algo::numbers(units_.size()), [&](usize i) {
                   return units_[i].package == package && !is_ready(i);
               });
    };
    for (usize i = 0; i < packages_.size(); i++)
        if (is_needed(i))
            wanted.push({fs::join(packages_[i].directory, directory_), i});
    // Everybody takes them in the same order. So two builds never wait for each other.
    algo::sort_by_key(wanted, [](const Wanted& w) -> Str { return w.directory; });
    for (const Wanted& w : wanted) {
        bool is_own = !own.is_empty() && w.package == packages_.size() - 1;
        auto lock = os::lock_file(fs::join(w.directory, ".lock"),
                                  is_own ? String(own)
                                         : fs::join(packages_[w.package].manifest.name, directory_));
        if (!lock)
            return lock.error();
        locks_.push(*core::move(lock));
        locked_.push(w.package);
    }
    // Another build may have made them meanwhile. Then we need not keep others waiting.
    look();
    for (usize i = locked_.size(); i-- > 0;)
        if (!is_needed(locked_[i])) {
            (void)locks_.take(i);
            (void)locked_.take(i);
        }
    // What has no marker may come from a build that was interrupted. Ninja cannot know this, if it
    // remembers the same file from an earlier build here. So it must not find any.
    for (const Unit& unit : units_)
        if (!unit.place.is_empty() && !unit.is_done)
            for (Str ending : {Str(".o"), Str(".pcm")})
                if (auto r = os::remove_file(result_file(unit, ending)); !r)
                    return r;
    return {};
}

// Needs the lock. `used` has the results of this build.
static Result<void> remove_unused(Str place, Str package, const Set<Str>& used) {
    String directory = fs::join(place, package);
    if (!fs::is_directory(directory))
        return {};
    auto files = os::list_files(directory);
    if (!files)
        return files.error();
    // The marker comes before the others, in alphabetical order too.
    for (Str file : *files) {
        auto point = text::last_position_of(file, ".");
        String result = fs::join(package, file.slice(0, point.value_or(file.size())));
        if (used.contains(result))
            continue;
        String path = fs::join(directory, file);
        auto unused = age(marker(place, result));
        if (!unused)
            unused = age(path);
        if (unused && *unused > life_time)
            if (auto r = os::remove_file(path); !r)
                return r;
    }
    return {};
}

Result<void> SharedResults::finish() {
    Set<Str> used;
    for (const Unit& unit : units_)
        used.insert(unit.result);
    for (auto [i, unit] : algo::enumerate(units_))
        // After an error some are missing. The others are complete: the compiler gives a file its name
        // when it is finished, and there were none before.
        if (!is_ready(i) && has_results(unit))
            if (auto r = os::write_file(marker(unit.place, unit.result), ""); !r)
                return r;
    for (usize i : locked_) {
        const Package& package = packages_[i];
        if (!package.is_member)
            continue;
        String place = fs::join(fs::join(package.directory, directory_), "obj");
        if (auto r = remove_unused(place, package.manifest.name, used); !r)
            return r;
    }
    return {};
}

}  // namespace cxx
