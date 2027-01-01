module cxx;

import core;
import env;
import fmt;
import fs;
import io;
import text;

namespace cxx {

String describe(const Error& error, Str current_directory) {
    String result;
    if (!error.file.is_empty()) {
        String relative;
        Str shown = error.file;
        if (fs::is_absolute(shown)) {
            relative = fs::relative_path(current_directory, shown);
            if (relative.size() < shown.size())
                shown = relative;
        }
        result.append(shown);
        if (error.line != 0)
            fmt::append(result, ":{}", error.line);
        result.append(": ");
    }
    fmt::append(result, "error: {}\n", error.message);
    if (!error.note.is_empty())
        fmt::append(result, "note: {}\n", error.note);
    return result;
}

int report(const Error& error, int status) {
    io::eprint("{}", describe(error, current_directory()));
    return status;
}

void warn(Str message, Str note) {
    io::eprintln("warning: {}", message);
    if (!note.is_empty())
        io::eprintln("note: {}", note);
}

String current_directory() {
    auto directory = env::current_directory();
    return directory ? *core::move(directory) : String(".");
}

}  // namespace cxx
