// The list of tests, and running them.
export module test:run;

import core;
import text;

export namespace test {

using core::Location, core::Str;

// A test. Must be a global variable. The name should be unique within the package.
class Case {
public:
    Case(Str name, void (*body)());
    Case(const Case&) = delete;

private:
    friend int run();
    Str name_;
    void (*body_)();
    Case* next_ = nullptr;
};

// Runs the tests, and returns the exit status for `main`: 0 if all pass. If the program has an
// argument, runs only the tests whose names contain it. `cxx test` generates a program that
// calls this.
int run();

// Reports that the current test failed.
void fail(Str message, Location at = Location::here());

}  // namespace test

// The panic that the last run_guarded caught.
struct CaughtPanic {
    text::String message;
    core::Location at;
};

// Calls a function. Returns the panic, if it ended that way.
core::Option<CaughtPanic> run_guarded(void (*function)(void*), void* argument);
