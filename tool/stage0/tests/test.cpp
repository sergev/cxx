#include "test.hpp"

#include <cstdio>
#include <vector>

struct Entry {
    const char* name;
    void (*body)();
};

static std::vector<Entry>& entries() {
    static std::vector<Entry> list;
    return list;
}

static int failures;

Case::Case(const char* name, void (*body)()) {
    entries().push_back({name, body});
}

void check(bool ok, const char* text, const char* file, int line) {
    if (ok)
        return;
    failures++;
    std::printf("%s:%d: failed: %s\n", file, line, text);
}

void check_equal(const std::string& actual, const std::string& expected, const char* file,
                 int line) {
    if (actual == expected)
        return;
    failures++;
    std::printf("%s:%d: failed:\n  actual:   %s\n  expected: %s\n", file, line, actual.c_str(),
                expected.c_str());
}

int main() {
    for (const auto& entry : entries()) {
        int before = failures;
        entry.body();
        if (failures != before)
            std::printf("FAILED %s\n", entry.name);
    }
    std::printf("%zu unit tests, %d failed checks\n", entries().size(), failures);
    return failures ? 1 : 0;
}
