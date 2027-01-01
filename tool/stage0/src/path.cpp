#include "path.hpp"

#include <vector>

namespace path {

std::string join(std::string_view dir, std::string_view name) {
    if (name.starts_with('/') || dir.empty() || dir == ".")
        return std::string(name);
    std::string result(dir);
    if (!result.ends_with('/'))
        result += '/';
    return result += name;
}

std::string parent(std::string_view p) {
    auto slash = p.rfind('/');
    if (slash == std::string_view::npos)
        return ".";
    return std::string(p.substr(0, slash == 0 ? 1 : slash));
}

std::string filename(std::string_view p) {
    return std::string(p.substr(p.rfind('/') + 1));
}

static std::vector<std::string_view> split(std::string_view p) {
    std::vector<std::string_view> parts;
    while (!p.empty()) {
        auto slash = p.find('/');
        std::string_view part = p.substr(0, slash);
        if (part == ".." && !parts.empty())
            parts.pop_back();
        else if (!part.empty())
            parts.push_back(part);
        if (slash == std::string_view::npos)
            break;
        p.remove_prefix(slash + 1);
    }
    return parts;
}

std::string relative(std::string_view from, std::string_view to) {
    auto a = split(from), b = split(to);
    std::size_t common = 0;
    while (common < a.size() && common < b.size() && a[common] == b[common])
        common++;
    std::string result;
    for (auto i = common; i < a.size(); i++)
        result = join(result, "..");
    for (auto i = common; i < b.size(); i++)
        result = join(result, b[i]);
    return result.empty() ? "." : result;
}

}  // namespace path
