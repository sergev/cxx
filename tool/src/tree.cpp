module cxx;

import core;
import algo;
import collections;
import fmt;
import fs;
import text;

namespace cxx {

class Tree {
public:
    Tree(const Vec<Package>& packages, bool shows_users)
        : packages_(packages), shows_users_(shows_users) {}

    String run(const Package& top) {
        add(top, "", "");
        return core::move(text_);
    }

private:
    struct Edge {
        const Package* package;  // at the other end
        const Dependency* dependency;
        bool is_dev;
    };

    const Vec<Package>& packages_;
    bool shows_users_;
    String text_{};
    Set<Str> shown_{};

    Vec<Edge> uses(const Package& package) const {
        Vec<Edge> edges;
        bool is_root = &package == &*packages_.last();
        usize count = package.manifest.active_dependencies().size();
        for (auto [i, dependency] : algo::enumerate(package.manifest.active_dependencies(is_root)))
            for (const Package& other : packages_)
                if (other.manifest.name == dependency->name)
                    edges.push({&other, dependency, i >= count});
        return edges;
    }

    Vec<Edge> users(const Package& package) const {
        Vec<Edge> edges;
        for (const Package& other : packages_)
            for (const Edge& edge : uses(other))
                if (edge.package == &package)
                    edges.push({&other, edge.dependency, edge.is_dev});
        return edges;
    }

    // What should be known about an edge, after the name and version.
    String remark(const Edge& edge) const {
        Vec<String> parts;
        const Dependency& dependency = *edge.dependency;
        // The version is only interesting if it is not the one that is used.
        Str version = edge.package->manifest.version;
        if (!dependency.version.is_empty() &&
            (shows_users_ || parse_version(dependency.version, 1) != parse_version(version, 3)))
            parts.push(text::concat("asks for ", dependency.version));
        if (edge.is_dev)
            parts.push(String("for tests"));
        return text::join(parts, ", ");
    }

    // Packages that do not come from the repository.
    String origin(const Package& package, const Edge& edge) const {
        const Package& root = *packages_.last();
        if (&package == &root)
            return String();
        if (package.label.is_empty())
            return fs::relative_path(root.directory, package.directory);
        return shows_users_ ? String() : edge.dependency->git.clone();
    }

    void add(const Package& package, Str branch, Str indentation,
             Option<const Edge&> from = core::none) {
        fmt::append(text_, "{}{} {}", branch, package.manifest.name, package.manifest.version);
        Vec<String> remarks;
        if (from) {
            remarks.push(origin(package, *from));
            remarks.push(remark(*from));
        }
        auto edges = shows_users_ ? users(package) : uses(package);
        bool is_new = shown_.insert(package.manifest.name);
        if (!is_new && !edges.is_empty())
            remarks.push(String("see above"));
        remarks.retain([](const String& s) { return !s.is_empty(); });
        if (!remarks.is_empty())
            fmt::append(text_, " ({})", text::join(remarks, ", "));
        text_.append("\n");
        if (!is_new)
            return;
        for (auto [i, edge] : algo::enumerate(edges)) {
            bool is_last = i + 1 == edges.size();
            add(*edge.package, text::concat(indentation, is_last ? Str("└── ") : Str("├── ")),
                text::concat(indentation, is_last ? Str("    ") : Str("│   ")), edge);
        }
    }
};

String format_tree(const Vec<Package>& packages) {
    return Tree(packages, false).run(*packages.last());
}

String format_users(const Vec<Package>& packages, Str name) {
    for (const Package& package : packages)
        if (package.manifest.name == name)
            return Tree(packages, true).run(package);
    return String();
}

}  // namespace cxx
