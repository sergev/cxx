#!/bin/bash
# End-to-end tests: run the cxx program in temporary directories.
#
#   tool/tests/e2e.sh [filter]     run the tests whose names contain the filter
#
# A test is a function called test_*. It runs in its own empty directory, and fails as
# soon as a check in it fails. CXX_TOOL selects the program to test.
set -u
cd "$(dirname "$0")/.." || exit 1
cxx=${CXX_TOOL:-$PWD/build/cxx}
packages=$(cd ../packages && pwd)

fail() {
    echo "line ${BASH_LINENO[1]}: $*" >&2
    exit 1
}

# expect <status> <command>...: run a command, keep its output in $out and $err
expect() {
    local expected=$1 status=0
    shift
    "$@" >"$tmp/out" 2>"$tmp/err" </dev/null || status=$?
    out=$(cat "$tmp/out")
    err=$(cat "$tmp/err")
    [ $status = "$expected" ] || fail "'$*' returned $status, expected $expected"$'\n'"$out"$'\n'"$err"
}

# contains <text> <part>
contains() {
    case $1 in
    *"$2"*) ;;
    *) fail "no '$2' in:"$'\n'"$1" ;;
    esac
}

# equal <actual> <expected>
equal() {
    [ "$1" = "$2" ] || fail "got '$1', expected '$2'"
}

test_program_starts() {
    expect 0 "$cxx" --version
    contains "$out" "cxx 0."
    expect 0 "$cxx" --help
    contains "$out" "cxx build"
    expect 2 "$cxx" biuld
    contains "$err" "error: unknown command 'biuld'"
}

test_new() {
    expect 0 "$cxx" new hello
    equal "$out" "Created program 'hello'"
    cd hello
    equal "$(cat .gitignore)" "build/"
    expect 0 "$cxx" run
    equal "$out" "Hello, world!"
    cd ..
    expect 1 "$cxx" new hello
    contains "$err" "'hello' already exists"
    expect 1 "$cxx" new std
    contains "$err" "'std' cannot be a package name"
    expect 1 "$cxx" new a/b
    [ ! -e a ] || fail "created 'a'"
}

test_new_library() {
    expect 0 "$cxx" new greet --lib
    cd greet
    expect 0 "$cxx" build
    cd ..
    package app greet
    echo 'import greet;
int main() { return greet::add(40, 2); }' >app/src/main.cpp
    cd app
    expect 42 "$cxx" run
}

# package <name> [dependency]...: create a package with path dependencies on its neighbours
package() {
    local name=$1
    shift
    mkdir -p "$name/src"
    {
        printf '[package]\nname = "%s"\nversion = "0.1.0"\n\n[dependencies]\n' "$name"
        for dependency; do
            printf '%s = { path = "../%s" }\n' "$dependency" "$dependency"
        done
    } >"$name/cxx.toml"
}

# Two libraries and a program: app -> shape -> num. `shape` has a partition and an
# implementation file.
make_app() {
    package num
    echo 'export module num;
export namespace num { int twice(int x) { return x * 2; } }' >num/src/lib.cppm
    package shape num
    echo 'export module shape;
export import :area;
export namespace shape { int perimeter(int a, int b); }' >shape/src/lib.cppm
    echo 'export module shape:area;
export namespace shape { int area(int a, int b) { return a * b; } }' >shape/src/area.cppm
    echo 'module shape;
import num;
int shape::perimeter(int a, int b) { return num::twice(a + b); }' >shape/src/perimeter.cpp
    package app shape
    echo 'import shape;
int main() { return shape::area(3, 4) + shape::perimeter(1, 2); }' >app/src/main.cpp
}

test_build() {
    make_app
    cd app/src
    expect 0 "$cxx" build
    contains "$out" "Compiling ../shape/src/area.cppm"
    contains "$out" "Linking build/debug/app"
    expect 18 ../build/debug/app

    expect 0 "$cxx" build
    contains "$out" "no work to do"

    expect 0 "$cxx" build --release
    expect 18 ../build/release/app
    expect 0 "$cxx" build
    contains "$out" "no work to do"
}

# compiled: the source files that the last command compiled, in alphabetical order
compiled() {
    echo "$out" | sed -n 's/.*Compiling //p' | LC_ALL=C sort | tr '\n' ' '
}

test_rebuild() {
    make_app
    cd app
    expect 0 "$cxx" build

    # an implementation file affects nothing else
    echo '// comment' >>../shape/src/perimeter.cpp
    expect 0 "$cxx" build
    equal "$(compiled)" "../shape/src/perimeter.cpp "

    # `num` is imported only by perimeter.cpp
    sed -i.bak 's/x \* 2/x * 3/' ../num/src/lib.cppm
    expect 0 "$cxx" build
    equal "$(compiled)" "../num/src/lib.cppm ../shape/src/perimeter.cpp "
    expect 21 build/debug/app

    # a partition affects everything that reaches it
    echo '// comment' >>../shape/src/area.cppm
    expect 0 "$cxx" build
    equal "$(compiled)" "../shape/src/area.cppm ../shape/src/lib.cppm ../shape/src/perimeter.cpp src/main.cpp "

    # only the contents count
    touch ../num/src/lib.cppm src/main.cpp
    expect 0 "$cxx" build
    contains "$out" "no work to do"

    # old results are removed: five objects and three modules are left
    equal "$(find build/debug/obj -type f | wc -l | tr -d ' ')" 8
}

test_new_import_and_removed_file() {
    make_app
    cd app
    expect 0 "$cxx" build
    rm ../shape/src/area.cppm
    expect 1 "$cxx" build
    contains "$err" "../shape/src/lib.cppm:2: error: module 'shape' has no partition ':area'"
    echo 'export module shape:area;
import num;
export namespace shape { int area(int a, int b) { return num::twice(a * b); } }' >../shape/src/area.cppm
    expect 0 "$cxx" build
    expect 30 build/debug/app
}

test_build_library() {
    make_app
    cd shape
    expect 0 "$cxx" build
    case $out in *Linking*) fail "a library was linked" ;; esac
}

test_compile_error() {
    package app
    echo 'int main() { return x; }' >app/src/main.cpp
    cd app
    expect 1 "$cxx" build
    contains "$out" "src/main.cpp:1:21: error:"
    contains "$err" "error: the build failed"
}

test_run() {
    package app
    echo 'extern "C" int puts(const char*);
int main(int argc, char** argv) {
    for (int i = 1; i < argc; i++) puts(argv[i]);
    return argc + 40;
}' >app/src/main.cpp
    cd app/src
    expect 41 "$cxx" run
    equal "$out$err" ""
    expect 43 "$cxx" run --release -- --release "two words"
    equal "$out" $'--release\ntwo words'

    # the program runs in the current directory, and a signal ends cxx too
    echo 'extern "C" char* getcwd(char*, unsigned long);
extern "C" int puts(const char*);
int main() { char dir[4096]; puts(getcwd(dir, sizeof dir)); }' >main.cpp
    expect 0 "$cxx" run
    equal "$out" "$(pwd -P)"
    echo 'int main() { __builtin_trap(); }' >main.cpp
    status=0
    ("$cxx" run) 2>/dev/null || status=$?
    [ $status -gt 128 ] || fail "status $status after a signal"

    # errors from the compiler go to standard error
    echo 'int main() { return x; }' >main.cpp
    expect 1 "$cxx" run
    equal "$out" ""
    contains "$err" "src/main.cpp:1:21: error:"
}

test_run_library() {
    make_app
    cd shape
    expect 1 "$cxx" run
    contains "$err" "the package is a library"
}

# A program that uses the library packages `core` and `sys` of this project.
test_panic_and_exit() {
    package app
    printf 'core = { path = "%s/core" }\nsys = { path = "%s/sys" }\n' "$packages" "$packages" >>app/cxx.toml
    echo 'import core;
import sys;
struct Global {
    ~Global() { (void)sys::write(sys::standard_output, core::bytes_of("bye\n")); }
} global;
int main() {
    if (sys::argument_count() == 1) return 7;
    if (sys::argument(1) == "exit") sys::exit(8);
    core::panic("out of cheese");
}' >app/src/main.cpp
    cd app
    expect 7 "$cxx" run
    equal "$out" "bye"
    expect 8 "$cxx" run -- exit
    equal "$out" "bye"
    expect 134 "$cxx" run -- panic
    equal "$out" ""
    equal "$err" "src/main.cpp:9: panic: out of cheese"
    if [ "$(uname)" = Linux ]; then
        contains "$(file build/debug/app)" "statically linked"
    fi
}

# Wrong format texts must not compile, and the message must say why.
test_format_errors() {
    package app
    printf 'core = { path = "%s/core" }\nfmt = { path = "%s/fmt" }\nsys = { path = "%s/sys" }\n' \
        "$packages" "$packages" "$packages" >>app/cxx.toml
    echo 'import core;
import fmt;
struct Unknown {};
int main() {
    (void)fmt::format("{} {}", 1);
    (void)fmt::format("{}", 1, 2);
    (void)fmt::format("{", 1);
    (void)fmt::format("}");
    (void)fmt::format("{:q}", 1);
    (void)fmt::format("{:x}", "text");
    (void)fmt::format("{:.2}", 1);
    (void)fmt::format("{:+}", true);
    (void)fmt::format("{}", Unknown{});
}' >app/src/main.cpp
    cd app
    expect 1 "$cxx" build
    contains "$out" "there are more '{}' than arguments"
    contains "$out" "there are more arguments than '{}'"
    contains "$out" "'{' has no closing '}'"
    contains "$out" "'}' has no opening '{'"
    contains "$out" "this type is unknown, or does not fit the argument"
    contains "$out" "decimals are only for floating-point numbers"
    contains "$out" "'+' and '0' are only for numbers"
    equal "$(echo "$out" | grep -c 'src/main.cpp:[0-9]*:[0-9]*: error:')" 9
}

# The first program in the README, with a path dependency.
test_hello_from_readme() {
    package hello
    printf 'io = { path = "%s/io" }\n' "$packages" >>hello/cxx.toml
    echo 'import io;

int main() {
    io::println("Hello, world!");
}' >hello/src/main.cpp
    cd hello
    expect 0 "$cxx" run
    equal "$out" "Hello, world!"
    if [ "$(uname)" = Linux ]; then
        contains "$(file build/debug/hello)" "statically linked"
    fi
}

test_standard_streams() {
    package app
    printf 'core = { path = "%s/core" }\nio = { path = "%s/io" }\ntext = { path = "%s/text" }\nsys = { path = "%s/sys" }\n' \
        "$packages" "$packages" "$packages" "$packages" >>app/cxx.toml
    echo 'import core;
import io;
import sys;
import text;
struct Global {
    ~Global() { io::println("global"); }
} global;
int main() {
    io::print("name? ");
    text::String line;
    while (*io::stdin().read_line(line))
        io::println("[{}]", line);
    io::eprintln("warning {}", 1);
    if (sys::argument_count() > 1)
        core::panic("stop");
}' >app/src/main.cpp
    cd app
    expect 0 "$cxx" build
    printf 'ann\nbob' | build/debug/app >out 2>err
    equal "$(cat out)" $'name? [ann]\n[bob]\nglobal'
    equal "$(cat err)" "warning 1"
    # the output before a panic is not lost, and comes before the message
    expect 134 "$cxx" run -- panic
    equal "$out" "name? "
    equal "$err" $'warning 1\nsrc/main.cpp:15: panic: stop'
}

# greet [line]...: a library with a test file that contains the given lines
greet() {
    package greet
    printf '\n[dev-dependencies]\ntest = { path = "%s/test" }\n' "$packages" >>greet/cxx.toml
    echo 'export module greet;
export namespace greet { int add(int a, int b) { return a + b; } }' >greet/src/lib.cppm
    mkdir -p greet/tests
    printf '%s\n' 'import greet;' 'import test;' "$@" >greet/tests/greet.cpp
}

test_tests_pass() {
    greet 'test::Case adds{"adds", [] { test::equal(greet::add(2, 2), 4); }};' \
        'test::Case other{"other", [] { test::check(true); }};'
    cd greet/src
    expect 0 "$cxx" test
    equal "$out$err" "2 passed, 0 failed"
    expect 0 "$cxx" test add
    equal "$out" "1 passed, 0 failed"
    expect 1 "$cxx" test nothing
    contains "$out" "there are no tests with 'nothing' in their names"
    expect 0 "$cxx" test --release
    expect 0 "$cxx" build
    expect 0 "$cxx" test
    # a program and its library can be tested too, without the program
    echo 'int main() { return 1; }' >main.cpp
    expect 0 "$cxx" test
}

test_tests_fail() {
    greet 'import core;' \
        'test::Case adds{"adds", [] {' \
        '    test::equal(greet::add(2, 2), 5);' \
        '    test::not_equal(1, 1);' \
        '    test::check(false);' \
        '    test::panics([] {});' \
        '    test::panics([] { core::panic("one"); }, "two");' \
        '}};' \
        'test::Case bad{"bad", [] { core::panic("stop"); }};' \
        'test::Case good{"good", [] {}};'
    printf 'core = { path = "%s/core" }\n' "$packages" >>greet/cxx.toml
    cd greet
    expect 1 "$cxx" test
    equal "$out" 'tests/greet.cpp:5: the values are not equal
    left:  4
    right: 5
tests/greet.cpp:6: the values are equal
    left:  1
    right: 1
tests/greet.cpp:7: the condition is false
tests/greet.cpp:8: there was no panic
tests/greet.cpp:9: the panic has another message: one
FAILED adds
tests/greet.cpp:11: panic: stop
FAILED bad
1 passed, 2 failed'
}

test_tests_errors() {
    greet
    cd greet
    expect 0 "$cxx" test
    equal "$out" "there are no tests"
    echo 'import num;' >tests/greet.cpp
    expect 1 "$cxx" test
    contains "$err" "tests/greet.cpp:1: error: module 'num' is imported, but is not in [dev-dependencies]"
    # other files may not use [dev-dependencies]
    printf 'export module greet;\nimport test;\n' >src/lib.cppm
    expect 1 "$cxx" test
    contains "$err" "src/lib.cppm:2: error: module 'test' is imported, but is not in [dependencies]"
    cd ..
    package app
    echo 'int main() {}' >app/src/main.cpp
    cd app
    expect 1 "$cxx" test
    contains "$err" "the package has no tests"
    mkdir tests
    touch tests/a.cpp
    expect 1 "$cxx" test
    contains "$err" "tests need the package 'test' in [dev-dependencies]"
}

# error <file> <text> <message>: write the file, and expect `cxx build` to fail
error() {
    echo "$2" >"$1"
    expect 1 "$cxx" build
    contains "$err" "$3"
}

test_manifest_errors() {
    expect 1 "$cxx" build
    contains "$err" "error: there is no cxx.toml in this directory or above it"
    package app
    echo 'int main() {}' >app/src/main.cpp
    cd app
    local start=$'[package]\nname = "app"\nversion = "0.1.0"'
    error cxx.toml "$start"$'\nlicence = "MIT"' "cxx.toml:4: error: unknown key 'licence' in [package]"
    error cxx.toml "$start"$'\n[dependencies]\nio = "0.1"' "cxx.toml:5: error: dependency 'io' is not a local directory"
    error cxx.toml "$start"$'\n[dependencies]\nio = {path = "../io"}' "cxx.toml:5: error: dependency 'io': cannot open"
    error cxx.toml "$start"$'\n[features]' "cxx.toml:4: error: [features] is not supported yet"
    error cxx.toml 'x' "cxx.toml:1: error: expected '=' after 'x'"
}

test_dependency_errors() {
    make_app
    package num app
    cd app
    expect 1 "$cxx" build
    contains "$err" "packages depend on each other: app -> shape -> num -> app"
    cd ..
    package num
    sed -i.bak 's/"num"/"other"/' num/cxx.toml
    cd app
    expect 1 "$cxx" build
    contains "$err" "../shape/cxx.toml:6: error: dependency 'num' is a package called 'other'"
}

test_module_errors() {
    make_app
    cd app
    error src/main.cpp $'import shape;\nimport num;\nint main() {}' "src/main.cpp:2: error: module 'num' is imported, but is not in [dependencies]"
    error src/main.cpp $'#include <cstdio>\nint main() {}' "'cstdio' file not found"
    cd ../shape
    error src/lib.cppm $'\nexport module shap;' "src/lib.cppm:2: error: the library of package 'shape' must be the module 'shape'"
}

test_import_cycle() {
    package loop
    printf 'export module loop;\nimport :a;\n' >loop/src/lib.cppm
    printf 'export module loop:a;\nimport :b;\n' >loop/src/a.cppm
    printf 'export module loop:b;\nimport :a;\n' >loop/src/b.cppm
    cd loop
    expect 1 "$cxx" build
    contains "$err" "modules import each other: loop:a -> loop:b -> loop:a"
}

test_toolchain_errors() {
    package app
    echo 'int main() {}' >app/src/main.cpp
    cd app
    CXX_LLVM=/no/such/dir expect 1 "$cxx" build
    contains "$err" "error: Clang is not found"
    contains "$err" "note: CXX_LLVM is set to '/no/such/dir'"
    mkdir old
    printf '#!/bin/sh\necho clang version 18.1.0\n' >old/clang++
    chmod +x old/clang++
    CXX_LLVM=$PWD/old expect 1 "$cxx" build
    contains "$err" "is version 18, but 23 or later is needed"
}

test_unusual_directory_name() {
    mkdir "it's a \$dir: #1"
    cd "it's a \$dir: #1"
    make_app
    cd app
    expect 18 "$cxx" run
}

# Run the tests a few at a time. Each one has its own files, so they cannot disturb
# each other.
all=$(mktemp -d) || exit 1
trap 'rm -rf "${all:?}"' EXIT
names=$(declare -F | sed -n 's/^declare -f \(test_.*\)/\1/p' | grep -- "${1:-}")
count=0
for name in $names; do
    mkdir "$all/$name" "$all/$name/work"
    (
        tmp=$all/$name
        cd "$tmp/work" || exit 1
        $name
        touch "$tmp/passed"
    ) >"$all/$name/log" 2>&1 &
    count=$((count + 1))
    [ $((count % 4)) != 0 ] || wait
done
wait

failed=0
for name in $names; do
    [ ! -e "$all/$name/passed" ] || continue
    echo "FAILED $name"
    cat "$all/$name/log"
    failed=$((failed + 1))
done
echo "$count end-to-end tests, $failed failed"
[ $failed = 0 ] && [ $count != 0 ]
