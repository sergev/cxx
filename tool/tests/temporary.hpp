// A temporary directory for a test. Its files are removed when the test ends.
#pragma once

#include <string>

#include "os.hpp"
#include "path.hpp"

class Temporary {
public:
    Temporary() {
        auto made = os::capture({"/usr/bin/mktemp", "-d"});
        if (made && made->status == 0 && made->out.size() > 1)
            dir = *os::real_path(made->out.substr(0, made->out.size() - 1));
    }
    Temporary(const Temporary&) = delete;
    ~Temporary() {
        if (!dir.empty())
            (void)os::run({"/bin/rm", "-rf", dir});
    }

    // Writes a file, and creates its directory.
    void write(const std::string& name, const std::string& text) const {
        std::string file = path::join(dir, name);
        (void)os::make_directories(path::parent(file));
        (void)os::write_file(file, text);
    }

    std::string dir;
};
