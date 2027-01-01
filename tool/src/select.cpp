module cxx;

import core;
import algo;
import collections;
import fmt;
import text;

namespace cxx {

static VersionGroup group_of(Str name, const Version& version) {
    return {String(name), version.major, version.major == 0 ? version.minor : 0};
}

// Adds the requirements of a published version, for all systems.
static void add_requirements(Deque<Requirement>& waiting, Str name, const IndexEntry& entry) {
    for (const auto* list :
         {&entry.dependencies, &entry.macos_dependencies, &entry.linux_dependencies})
        for (const NamedRequirement& dependency : *list)
            waiting.push_back({.name = dependency.name.clone(),
                               .minimum = dependency.minimum,
                               .by = fmt::format("{} {}", name, entry.version)});
}

Result<const IndexEntry*> Selector::find(const Requirement& requirement) {
    auto index = repository_.index(requirement.name);
    if (!index)
        return index.error();
    auto error = [&](Str message, Str note) {
        return Error(message, requirement.file, requirement.line, note);
    };
    if (index->is_empty())
        return error(fmt::format("package '{}', needed by '{}', is not in the repository",
                                 requirement.name, requirement.by),
                     fmt::format("the repository is '{}'", repository_.location()));

    auto locked = locked_.find(requirement.name);
    bool is_locked = locked && accepts(requirement.minimum, locked->version);
    Vec<String> versions;
    for (const IndexEntry& entry : *index) {
        bool is_this = is_locked && entry.version == locked->version;
        if (keep_ && is_locked ? is_this
                               : accepts(requirement.minimum, entry.version) &&
                                     (!entry.yanked || is_this))
            return &entry;
        versions.push(fmt::format("{}{}", entry.version, entry.yanked ? Str(" (yanked)") : Str()));
    }
    String all = text::join(versions, ", ");
    if (keep_ && is_locked)
        return error(fmt::format("cxx.lock has '{}' {}, which is not in the repository",
                                 requirement.name, locked->version),
                     fmt::format("the repository '{}' has {}", repository_.location(), all));
    return error(fmt::format("no published version of '{}' satisfies '{}', which needs {}",
                             requirement.name, requirement.by, requirement.minimum),
                 fmt::format("the repository has {}", all));
}

// Visits every version that any visited version asks for, and remembers the highest. Goes on
// level by level, so that a repository can load many indexes at once.
Result<void> Selector::visit_all(Local local) {
    Map<String, Set<Version>> visited;
    Deque<Requirement> waiting;
    usize next_root = 0;
    for (;;) {
        // `local` may add more of them.
        while (next_root < roots_.size())
            waiting.push_back(roots_[next_root++].clone());
        if (waiting.is_empty())
            return {};
        Vec<Requirement> level;
        Vec<Repository::Wanted> wanted;
        for (usize count = waiting.size(); count > 0; count--) {
            Requirement requirement = *waiting.pop_front();
            auto is_local = local(requirement);
            if (!is_local)
                return is_local.error();
            if (*is_local)
                continue;
            Repository::Wanted one{requirement.name.clone(), core::none, {}};
            if (auto locked = locked_.find(requirement.name);
                keep_ && locked && accepts(requirement.minimum, locked->version))
                one = {requirement.name.clone(), locked->version, locked->checksum.clone()};
            wanted.push(core::move(one));
            level.push(core::move(requirement));
        }
        if (auto r = repository_.load(wanted); !r)
            return r;
        for (const Requirement& requirement : level) {
            auto entry = find(requirement);
            if (!entry)
                return entry.error();
            const Version& version = (*entry)->version;
            auto& best =
                chosen_.get_or_insert(group_of(requirement.name, version), [&] { return *entry; });
            if (best->version < version)
                best = *entry;
            if (visited.get_or_insert(requirement.name.clone()).insert(version))
                add_requirements(waiting, requirement.name, **entry);
        }
    }
}

Result<Vec<Selected>> Selector::run(Local local) {
    if (auto r = visit_all(local); !r)
        return r.error();

    // Start again from the top and follow only the chosen versions. Others may have asked for
    // packages that nobody needs now.
    struct Needed {
        const IndexEntry* entry;
        Requirement requirement;
    };
    Map<String, Needed> needed;
    Deque<Requirement> waiting;
    for (const Requirement& root : roots_)
        waiting.push_back(root.clone());
    while (!waiting.is_empty()) {
        Requirement requirement = *waiting.pop_front();
        auto is_local = local(requirement);
        if (!is_local)
            return is_local.error();
        if (*is_local)
            continue;
        const IndexEntry* entry = chosen_[group_of(requirement.name, requirement.minimum)];
        auto found = needed.find(requirement.name);
        if (!found) {
            add_requirements(waiting, requirement.name, *entry);
            needed.insert(requirement.name.clone(), {entry, core::move(requirement)});
        } else if (found->entry != entry) {
            const Requirement& other = found->requirement;
            // The place of the one that is in a manifest of the user, if any.
            const Requirement& place = requirement.file.is_empty() ? other : requirement;
            return Error(fmt::format("'{}' needs '{}' {}, but '{}' needs {}", other.by, other.name,
                                     other.minimum, requirement.by, requirement.minimum),
                         place.file, place.line,
                         "these versions are incompatible, and a build can contain only one");
        }
    }

    Vec<Selected> result;
    for (auto [name, item] : needed)
        result.push({name.clone(), item.entry});
    algo::sort_by_key(result, [](const Selected& s) -> Str { return s.name; });
    for (const Selected& selected : result) {
        auto locked = locked_.find(selected.name);
        if (locked && locked->version == selected.entry->version &&
            locked->checksum != selected.entry->checksum)
            return Error(fmt::format("'{}' {} in the repository is not the same as in cxx.lock",
                                     selected.name, selected.entry->version),
                         "", 0,
                         "published versions never change, so do not trust this repository "
                         "before you know the reason");
    }
    return result;
}

}  // namespace cxx
