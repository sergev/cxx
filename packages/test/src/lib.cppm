// Package `test`: test cases and assertions.
//
// A test is a global object that registers itself:
//
//     static test::Case adds{"adds", [] {
//         test::equal(greet::add(2, 2), 4);
//     }};
//
// `cxx test` compiles all files in tests/ into one program and runs it. A failed assertion is
// reported and the test goes on. A panic ends the test, but not the others; what the test
// owned is then not released.
//
// A test may start threads. Assertions and `panics` also work there, but another panic in such a
// thread ends the whole program.
export module test;

export import :run;
export import :assert;
import :recover;
