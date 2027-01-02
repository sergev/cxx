module cxx;

import core;
import algo;
import collections;
import fmt;
import fs;
import text;
import toml;

namespace cxx {

static usize count_dependencies(const Manifest& m) {
    return m.dependencies.size() + m.macos_dependencies.size() + m.linux_dependencies.size() +
           m.dev_dependencies.size();
}

static Option<const Dependency&> find_in(const Vec<Dependency>& list, Str name) {
    return algo::find_if(list, [&](const Dependency& d) { return d.name == name; });
}

// The same, in any section.
static Option<const Dependency&> find_anywhere(const Manifest& m, Str name) {
    for (const auto* list : {&m.dependencies, &m.macos_dependencies, &m.linux_dependencies,
                             &m.dev_dependencies})
        if (auto found = find_in(*list, name))
            return found;
    return core::none;
}

static Error cannot_change(Str file, i32 line, Str name) {
    return Error(fmt::format("'{}' is written in a way that cxx cannot change", name), file, line,
                 "please edit the file yourself");
}

// The text in lines, each with its end.
static Vec<Str> split_lines(Str text) {
    Vec<Str> lines;
    usize start = 0;
    for (auto [i, c] : algo::enumerate(text))
        if (c == '\n') {
            lines.push(text.slice(start, i + 1));
            start = i + 1;
        }
    if (start < text.size())
        lines.push(text.slice_from(start));
    return lines;
}

// The lines with `added` instead of those from `start` to `end`.
static String replace_lines(const Vec<Str>& lines, usize start, usize end, Str added) {
    String result;
    for (Str line : algo::take(lines, start))
        result.append(line);
    if (!added.is_empty() && !result.is_empty() && !text::ends_with(result, "\n"))
        result.append("\n");
    result.append(added);
    for (Str line : algo::skip(lines, end))
        result.append(line);
    return result;
}

Result<String> add_dependency(Str text, Str file, Str name, Str version, bool is_dev) {
    auto manifest = parse_manifest(text, file);
    if (!manifest)
        return manifest.error();
    auto root = parse_toml(text, file);
    if (!root)
        return root.error();
    Str section = is_dev ? Str("dev-dependencies") : Str("dependencies");
    const auto& list = is_dev ? manifest->dev_dependencies : manifest->dependencies;
    const auto lines = split_lines(text);
    Str end = text::contains(text, "\r\n") ? Str("\r\n") : Str("\n");
    String added = fmt::format("{} = \"{}\"{}", name, version, end);

    // Whether a text has the new dependency in the right place, and still all others.
    auto is_right = [&](Str changed) {
        auto result = parse_manifest(changed, file);
        if (!result || count_dependencies(*result) != count_dependencies(*manifest) + 1)
            return false;
        auto found = find_in(is_dev ? result->dev_dependencies : result->dependencies, name);
        return found && found->version == version;
    };
    // A value can have several lines, so the first one that fits after `line` is the right one.
    auto add_after = [&](i32 line) -> Option<String> {
        for (usize i = static_cast<usize>(line); i <= lines.size(); i++) {
            String changed = replace_lines(lines, i, i, added);
            if (is_right(changed))
                return changed;
            if (i < lines.size() && text::starts_with(text::trim(lines[i]), "["))
                break;  // the next section
        }
        return core::none;
    };

    auto table = root->find(section);
    if (!list.is_empty()) {
        const Dependency* before = &*list.last();
        if (algo::is_sorted(algo::collect<Vec<Str>>(
                algo::map(list, [](const Dependency& d) { return d.name.as_str(); })))) {
            before = nullptr;
            for (const Dependency& dependency : list)
                if (dependency.name.as_str() < name)
                    before = &dependency;
        }
        if (auto changed = add_after(before ? before->line : table->line))
            return *core::move(changed);
    }
    if (table)
        if (auto changed = add_after(table->line))
            return *core::move(changed);
    String section_text = fmt::format("{}[{}]{}{}", end, section, end, added);
    String changed = replace_lines(lines, lines.size(), lines.size(), section_text);
    if (is_right(changed))
        return changed;
    return cannot_change(file, table ? table->line : 0, section);
}

Result<String> remove_dependency(Str text, Str file, Str name) {
    String result(text);
    while (true) {
        auto manifest = parse_manifest(result, file);
        if (!manifest)
            return manifest.error();
        auto dependency = find_anywhere(*manifest, name);
        if (!dependency)
            return result;
        // Its value can have several lines.
        const auto lines = split_lines(result);
        const usize start = static_cast<usize>(dependency->line) - 1;
        Option<String> shorter;
        for (usize end = start + 1; end <= lines.size() && !shorter; end++) {
            String changed = replace_lines(lines, start, end, "");
            auto rest = parse_manifest(changed, file);
            if (rest && count_dependencies(*rest) == count_dependencies(*manifest) - 1)
                shorter = core::move(changed);
        }
        if (!shorter)
            return cannot_change(file, dependency->line, name);
        result = *core::move(shorter);
    }
}

Result<String> change_requirement(Str text, Str file, Str name, Str version) {
    String result(text);
    while (true) {
        auto manifest = parse_manifest(result, file);
        if (!manifest)
            return manifest.error();
        Option<const Dependency&> dependency;
        for (const auto* list : {&manifest->dependencies, &manifest->macos_dependencies,
                                 &manifest->linux_dependencies, &manifest->dev_dependencies})
            if (auto found = find_in(*list, name);
                found && !found->version.is_empty() && found->version != version && !dependency)
                dependency = found;
        if (!dependency)
            return result;
        usize start = 0;
        for (Str line : algo::take(split_lines(result), static_cast<usize>(dependency->line) - 1))
            start += line.size();
        String old = toml::quote(dependency->version);
        auto position = text::position_of(result.as_str().slice_from(start), old);
        if (!position)
            return cannot_change(file, dependency->line, name);
        start += *position;
        result = text::concat(result.slice(0, start), toml::quote(version),
                              result.as_str().slice_from(start + old.size()));
    }
}

String requirement_text(const Version& version) {
    return version.patch == 0 ? fmt::format("{}.{}", version.major, version.minor)
                              : fmt::format("{}", version);
}

// Finds out which version to ask for. `wanted` is "" for the newest.
static Result<String> choose_requirement(Repository& repository, const Map<String, String>& members,
                                         Str name, Str wanted) {
    Option<Version> minimum;
    if (!wanted.is_empty()) {
        minimum = parse_version(wanted, 1);
        if (!minimum)
            return Error(fmt::format("'{}' is not a version such as '0.1'", wanted));
    }
    // A member of the workspace takes the place of all published versions.
    if (auto directory = members.find(name)) {
        auto manifest = load_manifest(*directory);
        if (!manifest)
            return manifest.error();
        return minimum ? String(wanted) : requirement_text(*parse_version(manifest->version, 3));
    }
    auto index = repository.index(name);
    if (!index)
        return index.error();
    if (index->is_empty())
        return Error(fmt::format("there is no package '{}' in '{}'", name, repository.location()));
    Option<Version> newest;
    bool is_accepted = false;
    for (const IndexEntry& entry : *index) {
        if (entry.yanked)
            continue;
        newest = entry.version;  // they are sorted
        is_accepted |= minimum && accepts(*minimum, entry.version);
    }
    if (!newest)
        return Error(fmt::format("all versions of '{}' are yanked", name));
    if (!minimum)
        return requirement_text(*newest);
    if (!is_accepted)
        return Error(fmt::format("no published version of '{}' satisfies {}", name, wanted), "", 0,
                     fmt::format("the newest version is {}", *newest));
    return String(wanted);
}

// Writes the manifest, and finds out whether all packages fit together. Gets their files too. After
// an error, the manifest is as before.
static Result<void> apply(Str directory, Str file, Str old, Str text) {
    if (text == old)
        return {};
    if (auto r = os::write_file(file, text); !r)
        return r;
    auto loaded = load_packages(directory);
    if (loaded)
        return {};
    if (auto r = os::write_file(file, old); !r)
        return r;
    Error error = loaded.error();
    if (error.note.is_empty())
        error.note = String("cxx.toml was not changed");
    return error;
}

Result<Vec<String>> add_packages(Str directory, const Vec<String>& packages, bool is_dev) {
    auto home = home_directory();
    if (!home)
        return home.error();
    auto location = repository_location(*home);
    if (!location)
        return location.error();
    auto members = find_workspace_members(directory);
    if (!members)
        return members.error();
    Repository repository(*location, *home);

    String file = fs::join(directory, "cxx.toml");
    auto old = os::read_text(file);
    if (!old)
        return old.error();
    String text = old->clone();
    Vec<String> messages;
    for (Str package : packages) {
        auto parts = text::split_once(package, "@");
        Str name = parts ? parts->before : package, wanted = parts ? parts->after : Str();
        if (parts && wanted.is_empty())
            return Error(fmt::format("the version is missing after '{}'", package));
        if (Str reason = check_package_name(name); !reason.is_empty())
            return Error(fmt::format("'{}' cannot be a package name: {}", name, reason));
        auto manifest = parse_manifest(text, file);
        if (!manifest)
            return manifest.error();
        if (name == manifest->name)
            return Error("a package cannot depend on itself");

        // [dependencies] is also for tests, but not the other way round.
        auto present = find_in(manifest->dependencies, name);
        Str section = "[dependencies]";
        if (!present) {
            present = find_in(manifest->dev_dependencies, name);
            section = "[dev-dependencies]";
            if (present && !is_dev)
                return Error(fmt::format("'{}' is in [dev-dependencies]", name), file,
                             present->line,
                             fmt::format("'cxx remove {}' removes it there", name));
        }
        if (!present) {
            if (auto other = find_anywhere(*manifest, name))
                return Error(fmt::format("'{}' is already a dependency for one system", name), file,
                             other->line);
            auto version = choose_requirement(repository, *members, name, wanted);
            if (!version)
                return version.error();
            auto changed = add_dependency(text, file, name, *version, is_dev);
            if (!changed)
                return changed.error();
            text = *core::move(changed);
            messages.push(fmt::format("Added {} {} to [{}]", name, *version,
                                      is_dev ? Str("dev-dependencies") : Str("dependencies")));
        } else if (wanted.is_empty() || present->version == wanted) {
            messages.push(fmt::format("{} is already in {}", name, section));
        } else if (present->version.is_empty()) {
            return Error(fmt::format("'{}' does not come from the repository", name), file,
                         present->line, "remove 'path' or 'git' to use a version");
        } else {
            auto version = choose_requirement(repository, *members, name, wanted);
            if (!version)
                return version.error();
            auto changed = change_requirement(text, file, name, *version);
            if (!changed)
                return changed.error();
            messages.push(
                fmt::format("Changed {} from {} to {}", name, present->version, *version));
            text = *core::move(changed);
        }
    }
    if (auto r = apply(directory, file, *old, text); !r)
        return r.error();
    return messages;
}

Result<Vec<String>> remove_packages(Str directory, const Vec<String>& packages) {
    String file = fs::join(directory, "cxx.toml");
    auto text = os::read_text(file);
    if (!text)
        return text.error();
    Vec<String> messages;
    for (Str name : packages) {
        auto manifest = parse_manifest(*text, file);
        if (!manifest)
            return manifest.error();
        if (!find_anywhere(*manifest, name))
            return Error(fmt::format("'{}' is not a dependency", name), file);
        auto changed = remove_dependency(*text, file, name);
        if (!changed)
            return changed.error();
        text = *core::move(changed);
        messages.push(fmt::format("Removed {}", name));
    }
    if (auto r = os::write_file(file, *text); !r)
        return r.error();
    return messages;
}

Result<Vec<String>> update_packages(Str directory, const Vec<String>& packages) {
    auto home = home_directory();
    if (!home)
        return home.error();
    auto location = repository_location(*home);
    if (!location)
        return location.error();
    auto members = find_workspace_members(directory);
    if (!members)
        return members.error();
    String file = fs::join(directory, "cxx.toml");
    auto old = os::read_text(file);
    if (!old)
        return old.error();
    auto manifest = parse_manifest(*old, file);
    if (!manifest)
        return manifest.error();

    for (Str name : packages) {
        auto dependency = find_anywhere(*manifest, name);
        if (!dependency)
            return Error(fmt::format("'{}' is not a dependency", name), file);
        if (dependency->version.is_empty())
            return Error(fmt::format("'{}' does not come from the repository", name), file,
                         dependency->line);
        if (members->contains(name))
            return Error(fmt::format("'{}' is a local package of the workspace", name), file,
                         dependency->line);
    }

    // What the manifest asks for now. It can mention a package in several sections.
    Map<Str, Version> present;
    for (const auto* list : {&manifest->dependencies, &manifest->macos_dependencies,
                             &manifest->linux_dependencies, &manifest->dev_dependencies})
        for (const Dependency& dependency : *list) {
            Str name = dependency.name;
            if (dependency.version.is_empty() || members->contains(name) ||
                (!packages.is_empty() && !algo::contains(packages, name)))
                continue;
            Version& minimum = present.find_or_insert(name);
            minimum = core::max(minimum, *parse_version(dependency.version, 1));
        }

    Repository repository(*location, *home);
    Vec<Repository::Wanted> wanted;
    for (auto [name, minimum] : present)
        wanted.push({.name = String(name)});
    if (auto r = repository.load(wanted); !r)
        return r.error();

    String text = old->clone();
    Vec<String> messages;
    bool is_changed = false;
    for (auto [name, minimum] : present) {
        auto index = repository.index(name);
        if (!index)
            return index.error();
        Version best = minimum, newest = minimum;
        for (const IndexEntry& entry : *index) {
            if (entry.yanked || entry.version < newest)
                continue;
            newest = entry.version;  // they are sorted
            if (accepts(minimum, entry.version))
                best = entry.version;
        }
        if (best != minimum) {
            auto changed = change_requirement(text, file, name, requirement_text(best));
            if (!changed)
                return changed.error();
            text = *core::move(changed);
            is_changed = true;
            messages.push(fmt::format("Updated {} from {} to {}", name, requirement_text(minimum),
                                      requirement_text(best)));
        }
        if (newest != best)
            messages.push(fmt::format("{} {} is incompatible; 'cxx add {}@{}' changes to it", name,
                                      newest, name, requirement_text(newest)));
    }
    if (auto r = apply(directory, file, *old, text); !r)
        return r.error();
    if (!is_changed)
        messages.push(String("Nothing to update"));
    return messages;
}

}  // namespace cxx
