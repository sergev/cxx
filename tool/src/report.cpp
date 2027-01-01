#include "report.hpp"

#include "os.hpp"

std::string describe(const Error& error, const std::string& current_dir) {
    std::string text;
    if (!error.file.empty()) {
        std::string inside = current_dir + "/";
        text += error.file.starts_with(inside) ? error.file.substr(inside.size()) : error.file;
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
