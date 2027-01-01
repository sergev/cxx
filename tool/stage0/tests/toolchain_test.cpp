#include "test.hpp"
#include "toolchain.hpp"

TEST(compiler_versions) {
    CHECK(clang_major_version("Homebrew clang version 23.1.8") == 23);
    CHECK(clang_major_version("Ubuntu clang version 24.0.0 (++2026)") == 24);
    CHECK(clang_major_version("clang version 9.0.1") == 9);
    CHECK(clang_major_version("Apple clang version 21.0.0 (clang-2100.5.3.3)") == 0);
    CHECK(clang_major_version("g++ (GCC) 15.1.0") == 0);
}

TEST(ninja_versions) {
    CHECK(version_at_least("1.11.0", 1, 11));
    CHECK(version_at_least("1.13.2.git", 1, 11));
    CHECK(version_at_least("2.0", 1, 11));
    CHECK(!version_at_least("1.9.0", 1, 11));
    CHECK(!version_at_least("", 1, 11));
}
