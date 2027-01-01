// A minimal test framework, until the `test` package exists.
#pragma once

#include <string>

struct Case {
    Case(const char* name, void (*body)());
};

void check(bool ok, const char* text, const char* file, int line);
void check_equal(const std::string& actual, const std::string& expected, const char* file,
                 int line);

#define TEST(name)                          \
    static void name();                     \
    static Case name##_case{#name, name};   \
    static void name()
#define CHECK(condition) check(bool(condition), #condition, __FILE__, __LINE__)
#define CHECK_EQUAL(actual, expected) check_equal(actual, expected, __FILE__, __LINE__)
