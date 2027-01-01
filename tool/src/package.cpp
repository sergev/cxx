#include "package.hpp"

#include <algorithm>

#include "os.hpp"
#include "path.hpp"

bool Package::has(SourceKind kind) const {
    return std::ranges::any_of(sources, [=](const Source& source) { return source.kind == kind; });
}

Result<std::vector<Source>> find_sources(const std::string& dir) {
    std::string src = path::join(dir, "src");
    std::vector<Source> sources;
    if (os::is_directory(src)) {
        auto files = os::list_files(src);
        if (!files)
            return files.error();
        for (const auto& file : *files) {
            std::string name = "src/" + file;
            if (file == "lib.cppm")
                sources.push_back({SourceKind::library, name});
            else if (file == "main.cpp")
                sources.push_back({SourceKind::program, name});
            else if (file.ends_with(".cppm"))
                sources.push_back({SourceKind::partition, name});
            else if (file.ends_with(".cpp"))
                sources.push_back({SourceKind::implementation, name});
        }
    }

    bool library = false, program = false;
    const Source* other = nullptr;
    for (const auto& source : sources) {
        if (source.kind == SourceKind::library)
            library = true;
        else if (source.kind == SourceKind::program)
            program = true;
        else if (!other)
            other = &source;
    }
    if (!library && !program)
        return Error{"the package has no src/lib.cppm and no src/main.cpp", dir};
    if (!library && other)
        return Error{"this file needs a src/lib.cppm, which defines the module it belongs to",
                     path::join(dir, other->path)};
    return sources;
}
