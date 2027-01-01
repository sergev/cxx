module env;

import core;
import sys;
import text;

namespace env {

Str program_name() {
    return sys::argument_count() > 0 ? sys::argument(0) : Str();
}

Variable Variables::Iterator::operator*() const {
    // An entry without "=" is not forbidden.
    return text::split_once(*entry_, "=")
        .map([](const text::Halves& halves) { return Variable{halves.before, halves.after}; })
        .value_or({*entry_, ""});
}

Option<Str> variable(Str name) {
    for (Variable v : variables())
        if (v.name == name)
            return v.value;
    return core::none;
}

static bool is_not_empty(Option<Str> value) {
    return value && !value->is_empty();
}

Option<Str> home_directory() {
    auto home = variable("HOME");
    return is_not_empty(home) ? home : core::none;
}

Str temporary_directory() {
    auto directory = variable("TMPDIR");
    return is_not_empty(directory) ? *directory : Str("/tmp");
}

sys::Result<text::String> current_directory() {
    char buffer[4096];
    return sys::current_directory(buffer).map([](Str path) { return text::String(path); });
}

}  // namespace env
