import core;
import cxx;
import test;

using namespace cxx;

static test::Case compilers{"clang_major_version", [] {
    test::equal(clang_major_version("Homebrew clang version 23.1.8"), 23);
    test::equal(clang_major_version("Ubuntu clang version 24.0.0 (++2026)"), 24);
    test::equal(clang_major_version("clang version 9.0.1"), 9);
    test::equal(clang_major_version("Apple clang version 21.0.0 (clang-2100.5.3.3)"), 0);
    test::equal(clang_major_version("g++ (GCC) 15.1.0"), 0);
}};

static test::Case versions{"version_at_least", [] {
    for (Str version : std::initializer_list<Str>{"1.11.0", "1.13.2.git", "2.0", "1.11\n"})
        test::check(version_at_least(version, 1, 11));
    for (Str version : std::initializer_list<Str>{"1.9.0", "1", ""})
        test::check(!version_at_least(version, 1, 11));
}};
