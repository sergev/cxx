#include "report.hpp"

#include "os.hpp"
#include "path.hpp"

std::string describe(const Error& error, const std::string& current_dir) {
    std::string text;
    if (!error.file.empty()) {
        std::string shown = error.file;
        if (shown.starts_with('/'))
            if (auto relative = path::relative(current_dir, shown); relative.size() < shown.size())
                shown = relative;
        text += shown;
        if (error.line)
            text += ":" + std::to_string(error.line);
        text += ": ";
    }
    text += "error: " + error.message + "\n";
    if (!error.note.empty())
        text += "note: " + error.note + "\n";
    return text;
}

int report(const Error& error, int status) {
    os::print_error(describe(error, os::current_directory()));
    return status;
}
