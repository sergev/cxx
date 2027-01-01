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

    std::string manifest = "[package]\nname = \"" + name + "\"\nversion = \"0.1.0\"\n\n[dependencies]\n";
    std::vector<std::pair<std::string, std::string>> files = {{".gitignore", "build/\n"}};
    if (library) {
        manifest += "\n[dev-dependencies]\ntest = \"0.1\"\n";
        files.push_back({"src/lib.cppm", "export module " + name +
                                             ";\n\n"
                                             "export namespace " + name +
                                             " {\n\n"
                                             "int add(int a, int b) {\n"
                                             "    return a + b;\n"
                                             "}\n\n"
                                             "}\n"});
        files.push_back({"tests/" + name + ".cpp", "import " + name +
                                                       ";\n"
                                                       "import test;\n\n"
                                                       "static test::Case adds{\"adds\", [] {\n"
                                                       "    test::equal(" + name +
                                                       "::add(2, 2), 4);\n"
                                                       "}};\n"});
    } else {
        manifest += "io = \"0.1\"\n";
        files.push_back({"src/main.cpp", "import io;\n\n"
                                         "int main() {\n"
                                         "    io::println(\"Hello, world!\");\n"
                                         "}\n"});
    }
    files.push_back({"cxx.toml", manifest});

    // The package directory itself must be new, even if someone creates it just now.
    if (auto r = os::make_new_directory(root); !r)
        return r;
    for (const auto& [file, text] : files) {
        const std::string target = path::join(root, file);
        if (auto r = os::make_directories(path::parent(target)); !r)
            return r;
        if (auto r = os::write_file(target, text); !r)
            return r;
    }
    return {};
}
