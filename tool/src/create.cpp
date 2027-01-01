module cxx;

import core;
import fmt;
import fs;

namespace cxx {

Result<void> create_package(Str directory, Str name, bool library) {
    if (Str reason = check_package_name(name); !reason.is_empty())
        return Error(fmt::format("'{}' cannot be a package name: {}", name, reason));
    String root = fs::join(directory, name);
    if (fs::exists(root))
        return Error(fmt::format("'{}' already exists", name));
    // The package directory itself must be new, even if someone creates it just now.
    if (auto r = os::make_new_directory(root); !r)
        return r;

    auto write = [&](Str file, Str text) -> Result<void> {
        String target = fs::join(root, file);
        if (auto r = os::make_directories(*fs::parent(target)); !r)
            return r;
        return os::write_file(target, text);
    };
    String manifest = fmt::format("[package]\nname = \"{}\"\nversion = \"0.1.0\"\n\n[dependencies]\n", name);
    if (auto r = write(".gitignore", "build/\n"); !r)
        return r;
    if (library) {
        manifest.append("\n[dev-dependencies]\ntest = \"0.1\"\n");
        if (auto r = write("src/lib.cppm", fmt::format(R"(export module {};

export namespace {} {{

int add(int a, int b) {{
    return a + b;
}}

}}
)",
                                                       name, name));
            !r)
            return r;
        if (auto r = write(fmt::format("tests/{}.cpp", name), fmt::format(R"(import {};
import test;

static test::Case adds{{"adds", [] {{
    test::equal({}::add(2, 2), 4);
}}}};
)",
                                                                          name, name));
            !r)
            return r;
    } else {
        manifest.append("io = \"0.1\"\n");
        if (auto r = write("src/main.cpp", R"(import io;

int main() {
    io::println("Hello, world!");
}
)");
            !r)
            return r;
    }
    return write("cxx.toml", manifest);
}

}  // namespace cxx
