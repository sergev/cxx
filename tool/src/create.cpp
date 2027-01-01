#include "create.hpp"

#include <utility>
#include <vector>

#include "manifest.hpp"
#include "os.hpp"
#include "path.hpp"

Result<void> create_package(const std::string& dir, const std::string& name, bool library) {
    if (auto reason = check_package_name(name); !reason.empty())
        return Error{"'" + name + "' cannot be a package name: " + reason};
    const std::string root = path::join(dir, name);
    if (os::exists(root))
        return Error{"'" + name + "' already exists"};

    std::vector<std::pair<std::string, std::string>> files = {
        {"cxx.toml", "[package]\nname = \"" + name + "\"\nversion = \"0.1.0\"\n\n[dependencies]\n"},
        {".gitignore", "build/\n"},
    };
    if (library)
        files.push_back({"src/lib.cppm", "export module " + name +
                                             ";\n\n"
                                             "export namespace " + name +
                                             " {\n\n"
                                             "int add(int a, int b) {\n"
                                             "    return a + b;\n"
                                             "}\n\n"
                                             "}\n"});
    else
        // Until the package `io` exists, the greeting needs a function of the C library.
        files.push_back({"src/main.cpp", "extern \"C\" int puts(const char* text);\n\n"
                                         "int main() {\n"
                                         "    puts(\"Hello, world!\");\n"
                                         "}\n"});

    // The package directory itself must be new, even if someone creates it just now.
    if (auto r = os::make_new_directory(root); !r)
        return r;
    if (auto r = os::make_directories(path::join(root, "src")); !r)
        return r;
    for (const auto& [file, text] : files)
        if (auto r = os::write_file(path::join(root, file), text); !r)
            return r;
    return {};
}
