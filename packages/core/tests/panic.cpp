import core;
import test;

using namespace core;


static test::Case handler{"panic handler", [] {
    u32 line = 0;
    test::panics([&] { line = __LINE__; panic("out of cheese"); }, "out of cheese");
    test::check(line != 0);
    // after one panic, the next one works too
    test::panics([] { panic("again"); }, "again");
}};

static test::Case checks{"check", [] {
    check(true, "not shown");
    test::panics([] { check(false, "shown"); }, "shown");
}};

static test::Case index_message{"message about an index", [] {
    test::panics([] { panic_index(10, 3, Location::here()); },
                         "index 10 is out of range for size 3");
    test::panics([] { panic_index(max_of<usize>, 0, Location::here()); },
                         "index 18446744073709551615 is out of range for size 0");
}};

static test::Case location{"location", [] {
    Location here = Location::here();
    test::equal(here.line, u32(__LINE__ - 1));
    test::check(Str::from_c(here.file).size() > 4);
}};
