#include "select.hpp"

#include <deque>

Selector::Group Selector::group_of(const std::string& name, const Version& version) {
    return {name, {version.major, version.major == 0 ? version.minor : 0}};
}

// The requirements of a published version, for all systems.
static std::vector<Requirement> requirements_of(const std::string& name, const IndexEntry& entry) {
    std::vector<Requirement> result;
    for (const auto* list :
         {&entry.dependencies, &entry.macos_dependencies, &entry.linux_dependencies})
        for (const auto& dependency : *list)
            result.push_back(
                {dependency.name, dependency.minimum, name + " " + entry.version.text()});
    return result;
}

Result<const IndexEntry*> Selector::find(const Requirement& requirement) {
    auto index = repository_.index(requirement.name);
    if (!index)
        return index.error();
    auto error = [&](const std::string& message, const std::string& note) {
        return Error{message, requirement.file, requirement.line, note};
    };
    if ((*index)->empty())
        return error("package '" + requirement.name + "', needed by '" + requirement.by +
                         "', is not in the repository",
                     "the repository is '" + repository_.dir() + "'");

    auto locked = locked_.find(requirement.name);
    bool is_locked = locked != locked_.end() && accepts(requirement.minimum, locked->second.version);
    std::string versions;
    for (const auto& entry : **index) {
        bool is_this = is_locked && entry.version == locked->second.version;
        if (keep_ && is_locked ? is_this
                               : accepts(requirement.minimum, entry.version) &&
                                     (!entry.yanked || is_this))
            return &entry;
        versions += (versions.empty() ? "" : ", ") + entry.version.text() +
                    (entry.yanked ? " (yanked)" : "");
    }
    if (keep_ && is_locked)
        return error("cxx.lock has '" + requirement.name + "' " + locked->second.version.text() +
                         ", which is not in the repository",
                     "the repository '" + repository_.dir() + "' has " + versions);
    return error("no published version of '" + requirement.name + "' satisfies '" +
                     requirement.by + "', which needs " + requirement.minimum.text(),
                 "the repository has " + versions);
}

Result<std::vector<Selected>> Selector::run(const Local& local) {
    // Visit every version that any visited version asks for, and remember the highest.
    std::set<std::pair<std::string, Version>> visited;
    std::deque<Requirement> waiting;
    std::size_t next_root = 0;
    for (;;) {
        if (waiting.empty()) {
            if (next_root == roots_.size())
                break;
            waiting.push_back(roots_[next_root++]);
        }
        Requirement requirement = waiting.front();
        waiting.pop_front();
        auto is_local = local(requirement);
        if (!is_local)
            return is_local.error();
        if (*is_local)
            continue;
        auto entry = find(requirement);
        if (!entry)
            return entry.error();
        auto& best = chosen_[group_of(requirement.name, (*entry)->version)];
        if (!best || best->version < (*entry)->version)
            best = *entry;
        if (visited.insert({requirement.name, (*entry)->version}).second)
            for (const auto& dependency : requirements_of(requirement.name, **entry))
                waiting.push_back(dependency);
    }

    // Start again from the top and follow only the chosen versions. Others may have asked for
    // packages that nobody needs now.
    struct Needed {
        const IndexEntry* entry;
        Requirement requirement;
    };
    std::map<std::string, Needed> needed;
    waiting.assign(roots_.begin(), roots_.end());
    for (; !waiting.empty(); waiting.pop_front()) {
        const Requirement requirement = waiting.front();
        auto is_local = local(requirement);
        if (!is_local)
            return is_local.error();
        if (*is_local)
            continue;
        const IndexEntry* entry = chosen_[group_of(requirement.name, requirement.minimum)];
        auto [position, is_new] = needed.insert({requirement.name, {entry, requirement}});
        if (is_new) {
            for (const auto& dependency : requirements_of(requirement.name, *entry))
                waiting.push_back(dependency);
        } else if (position->second.entry != entry) {
            const Requirement& other = position->second.requirement;
            // The place of the one that is in a manifest of the user, if any.
            const Requirement& place = requirement.file.empty() ? other : requirement;
            return Error{"'" + other.by + "' needs '" + other.name + "' " + other.minimum.text() +
                             ", but '" + requirement.by + "' needs " + requirement.minimum.text(),
                         place.file, place.line,
                         "these versions are incompatible, and a build can contain only one"};
        }
    }

    std::vector<Selected> result;
    for (const auto& [name, item] : needed) {
        auto locked = locked_.find(name);
        if (locked != locked_.end() && locked->second.version == item.entry->version &&
            locked->second.checksum != item.entry->checksum)
            return Error{"'" + name + "' " + item.entry->version.text() +
                             " in the repository is not the same as in cxx.lock",
                         "", 0,
                         "published versions never change, so do not trust this repository "
                         "before you know the reason"};
        result.push_back({name, *item.entry});
    }
    return result;
}
