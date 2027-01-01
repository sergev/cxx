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

tmp=$(mktemp -d) || exit 1
trap 'rm -rf "${tmp:?}"' EXIT
count=0 failed=0
for name in $(declare -F | sed -n 's/^declare -f \(test_.*\)/\1/p'); do
    case $name in *"${1:-}"*) ;; *) continue ;; esac
    count=$((count + 1))
    mkdir "$tmp/$name"
    (
        cd "$tmp/$name" || exit 1
        $name
    ) || { echo "FAILED $name"; failed=$((failed + 1)); }
done
echo "$count end-to-end tests, $failed failed"
[ $failed = 0 ]
