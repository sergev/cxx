#!/bin/bash
# End-to-end tests: run the cxx program in temporary directories.
#
#   tool/tests/e2e.sh [filter]     run the tests whose names contain the filter
#   TIMES=1 tool/tests/e2e.sh      also show how long each one takes
#
# A test is a function called test_*. It runs in its own empty directory, and fails as
# soon as a check in it fails. CXX_TOOL selects the program to test.
set -u
cd "$(dirname "$0")/.." || exit 1
cxx=${CXX_TOOL:-$PWD/build/cxx}
packages=$(cd ../packages && pwd)
tests=$PWD/tests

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
    contains "$out" "  build "
    expect 0 "$cxx" help build
    contains "$out" "Usage: cxx build [options]"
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
    expect 0 "$cxx" test
    equal "$out" "1 passed, 0 failed"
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

# A program that uses the library packages `core` and `sys`.
test_panic_and_exit() {
    package app
    printf 'core = "0.1"\nsys = "0.1"\n' >>app/cxx.toml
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
    printf 'core = "0.1"\nfmt = "0.1"\nsys = "0.1"\n' >>app/cxx.toml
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

# The first program in the README.
test_hello_from_readme() {
    package hello
    printf 'io = "0.1"\n' >>hello/cxx.toml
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
    printf 'core = "0.1"\nio = "0.1"\ntext = "0.1"\nsys = "0.1"\n' >>app/cxx.toml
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
    printf '\n[dev-dependencies]\ntest = "0.1"\n' >>greet/cxx.toml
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
    printf 'core = "0.1"\n' >>greet/cxx.toml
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

# release <name> <version> <value> [<dependency> <version>]...: publish a library with the
# function value(), which returns the given number plus the values of its dependencies
release() {
    local name=$1 version=$2 sum=$3 imports=
    shift 3
    mkdir -p "$name/src"
    printf '[package]\nname = "%s"\nversion = "%s"\n\n[dependencies]\n' "$name" "$version" >"$name/cxx.toml"
    while [ $# -gt 0 ]; do
        printf '%s = "%s"\n' "$1" "$2" >>"$name/cxx.toml"
        imports="$imports"$'\n'"import $1;"
        sum="$sum + $1::value()"
        shift 2
    done
    echo "export module $name;$imports
export namespace $name { int value() { return $sum; } }" >"$name/src/lib.cppm"
    (cd "$name" && expect 0 "$cxx" publish && contains "$out" "Published $name $version") || exit 1
}

# program <dependency> <version>...: create `app`, which returns the sum of the values
program() {
    local sum=0
    package app
    : >app/src/main.cpp
    while [ $# -gt 0 ]; do
        printf '%s = "%s"\n' "$1" "$2" >>app/cxx.toml
        echo "import $1;" >>app/src/main.cpp
        sum="$sum + $1::value()"
        shift 2
    done
    echo "int main() { return $sum; }" >>app/src/main.cpp
}

locked() {
    sed -n 's/^name = "\(.*\)"/\1/p; s/^version = "\(.*\)"/\1/p' "${1:-cxx.lock}" | tr '\n' ' '
}

# Tests of the repository use one of their own.
own_home() {
    export CXX_HOME=$PWD/home
    local_repository
}

# local_repository: use the directory `repo` in $CXX_HOME, and not the repository on the web
local_repository() {
    mkdir -p "$CXX_HOME"
    printf '[repository]\ndefault = "%s"\n' "$CXX_HOME/repo" >"$CXX_HOME/config.toml"
}

# Without config.toml. The proxy does not exist, so nothing is really asked for.
test_default_repository() {
    export CXX_HOME=$PWD/home https_proxy=http://127.0.0.1:1
    unset HTTPS_PROXY all_proxy ALL_PROXY no_proxy NO_PROXY
    program low 0.1
    cd app
    expect 1 "$cxx" build
    contains "$err" "error: cannot download 'https://cxxpkgs.github.io/index/low.toml'"
    expect 1 "$cxx" publish
    contains "$err" "error: cannot publish in 'https://cxxpkgs.github.io'"
    contains "$err" "set 'default' in '$CXX_HOME/config.toml' to its directory"
}

test_repository() {
    own_home
    release low 0.1.0 1
    release low 0.1.3 2
    release mid 1.0.0 10 low 0.1
    release top 1.0.0 20 low 0.1.2
    program mid 1 top 1
    cd app
    expect 34 "$cxx" run
    equal "$(locked)" "low 0.1.3 mid 1.0.0 top 1.0.0 "
    contains "$(cat cxx.lock)" 'requirements = ["mid 1.0.0", "top 1.0.0"]'
    expect 0 "$cxx" build --release
    contains "$out" "Compiling low-0.1.3/src/lib.cppm"

    # The same lockfile gives the same versions somewhere else, and the repository is not
    # needed for packages that are already there.
    mv ../home/repo/packages ../home/repo/hidden
    expect 34 "$cxx" run
    mv ../home/repo/hidden ../home/repo/packages
    cp -R ../app ../copy
    cp cxx.lock ../before
    CXX_HOME=$PWD/../other
    mkdir "$CXX_HOME"
    printf '[repository]\ndefault = "%s"\n' "$(cd .. && pwd)/home/repo" >"$CXX_HOME/config.toml"
    cd ../copy
    expect 34 "$cxx" run
    cmp cxx.lock ../before || fail "cxx.lock changed"
}

test_lockfile_keeps_versions() {
    own_home
    release low 0.1.5 5
    program low 0.1
    cd app
    expect 5 "$cxx" run
    cd ..
    release low 0.1.1 6
    cd app
    expect 5 "$cxx" run                     # a new version changes nothing
    equal "$(locked)" "low 0.1.5 "
    sed -i.bak 's/low = .*/low = "0.1.1"/' cxx.toml
    expect 6 "$cxx" run                     # a changed manifest does
    equal "$(locked)" "low 0.1.1 "
    sed -i.bak 's/low = .*/low = "0.1.2"/' cxx.toml
    expect 5 "$cxx" run
    sed -i.bak '/low = /d' cxx.toml
    echo 'int main() { return 9; }' >src/main.cpp
    expect 9 "$cxx" run
    equal "$(locked)" ""
}

test_yanked_versions() {
    own_home
    release low 0.1.0 7
    release low 0.1.1 2
    program low 0.1
    cp -R app new
    cd app
    expect 7 "$cxx" run
    sed -i.bak '/^version = "0.1.0"/,/^yanked/s/false/true/' "$CXX_HOME/repo/index/low.toml"
    expect 7 "$cxx" run                     # locked, so it still works
    printf '# a change\n[dev-dependencies]\nlow = "0.1"\n' >>cxx.toml
    cd ../new
    expect 2 "$cxx" run                     # a new project avoids it
    sed -i.bak 's/^yanked = false/yanked = true/' "$CXX_HOME/repo/index/low.toml"
    rm cxx.lock
    expect 1 "$cxx" build
    contains "$err" "no published version of 'low' satisfies 'app', which needs 0.1.0"
    contains "$err" "0.1.0 (yanked), 0.1.1 (yanked)"
}

test_version_conflict() {
    own_home
    release low 0.1.0 1
    release low 0.2.0 2
    release mid 1.0.0 10 low 0.1
    program low 0.2 mid 1
    cd app
    expect 1 "$cxx" build
    contains "$err" "cxx.toml:6: error: 'app' needs 'low' 0.2.0, but 'mid 1.0.0' needs 0.1.0"
    contains "$err" "note: these versions are incompatible"
}

test_damaged_package() {
    own_home
    release low 0.1.0 7
    program low 0.1
    cd app
    echo '// changed' >>"$CXX_HOME/repo/packages/low/0.1.0/src/lib.cppm"
    expect 1 "$cxx" build
    contains "$err" "the files of 'low' 0.1.0 do not match the checksum in the index"
    [ -z "$(ls "$CXX_HOME/packages/low")" ] || fail "a damaged package was kept"
    sed -i.bak '/changed/d' "$CXX_HOME/repo/packages/low/0.1.0/src/lib.cppm"
    rm "$CXX_HOME/repo/packages/low/0.1.0/src/lib.cppm.bak"
    expect 7 "$cxx" run
    # another package under the same version
    sed -i.bak 's/sha256:./sha256:x/' "$CXX_HOME/repo/index/low.toml"
    expect 1 "$cxx" build
    contains "$err" "'low' 0.1.0 in the repository is not the same as in cxx.lock"
}

test_builds_at_the_same_time() {
    own_home
    release low 0.1.0 1
    release mid 1.0.0 2 low 0.1
    program mid 1
    for i in 1 2 3 4; do cp -R app app$i; done
    for i in 1 2 3 4; do
        (cd app$i && "$cxx" run; echo $? >status) >app$i/log 2>&1 &
    done
    wait
    for i in 1 2 3 4; do equal "$(cat app$i/status app$i/log)" 3; done
    equal "$(ls "$CXX_HOME/packages/low" | wc -l | tr -d ' ')" 1
}

test_git_dependency() {
    own_home
    export GIT_CONFIG_GLOBAL=/dev/null GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.com
    export GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.com
    release low 0.1.0 1
    package color
    echo 'low = "0.1"' >>color/cxx.toml
    printf 'export module color;\nimport low;\nexport namespace color { int value() { return 40 + low::value(); } }\n' >color/src/lib.cppm
    (cd color && git init -q && git add . && git commit -qm one && git tag v1) || fail "git"
    program
    printf 'color = { git = "file://%s/color", tag = "v1" }\n' "$PWD" >>app/cxx.toml
    printf 'import color;\nint main() { return color::value(); }\n' >app/src/main.cpp
    cd app
    expect 41 "$cxx" run
    equal "$(locked)" "color 0.1.0 low 0.1.0 "
    contains "$(cat cxx.lock)" "commit = \"$(git -C ../color rev-parse HEAD)\""

    # A moved tag does not change the build, also when the files have to be fetched again.
    sed -i.bak 's/40/50/' ../color/src/lib.cppm
    (cd ../color && git commit -qam two && git tag -f v1 >/dev/null 2>&1 && git config uploadpack.allowAnySHA1InWant true)
    expect 41 "$cxx" run
    mv "$CXX_HOME/git" ../old-git
    expect 41 "$cxx" run
    rm cxx.lock
    expect 51 "$cxx" run

    sed -i.bak 's/"v1"/"v9"/' cxx.toml
    expect 1 "$cxx" build
    contains "$err" "cxx.toml:6: error: cannot get the tag 'v9' of 'color'"
}

test_workspace() {
    own_home
    release low 0.1.0 1
    release mid 1.0.0 10 low 0.1
    program mid 1
    (cd app && expect 11 "$cxx" run) || exit 1
    cp app/cxx.lock before
    echo 'directories = ["."]' >workspace.toml
    sed -i.bak 's/return 1;/return 2;/' low/src/lib.cppm
    cd app
    expect 12 "$cxx" run                    # `low` is used by `mid`, which is published too
    cmp cxx.lock ../before || fail "cxx.lock changed"
    sed -i.bak 's/0.1.0/0.2.0/' ../low/cxx.toml
    expect 1 "$cxx" build
    contains "$err" "'mid' needs 'low' 0.1.0, but the local package has version 0.2.0"
    rm ../workspace.toml
    # the other tests have a workspace further up
    expect 11 "$cxx" run
}

test_publish() {
    own_home
    release low 0.1.0 1
    cd low
    expect 0 "$cxx" publish
    equal "$out" "low 0.1.0 is already published"
    echo '// changed' >>src/lib.cppm
    expect 1 "$cxx" publish
    contains "$err" "low 0.1.0 is already published, with other contents"
    sed -i.bak 's/0.1.0/0.1.1/' cxx.toml
    rm cxx.toml.bak
    echo secret >.env
    expect 0 "$cxx" publish
    contains "$err" "warning: low 0.1.1 has no LICENSE"
    equal "$(cd "$CXX_HOME/repo/packages/low/0.1.1" && ls -A | tr '\n' ' ')" "cxx.toml src "
    equal "$(grep -c '^version' "$CXX_HOME/repo/index/low.toml")" 2

    sed -i.bak 's/0.1.1/0.1.2/' cxx.toml
    rm cxx.toml.bak
    touch LICENSE
    expect 0 "$cxx" publish
    equal "$err" ""

    sed -i.bak 's/0.1.2/0.1.3/' cxx.toml
    echo 'broken' >>src/lib.cppm
    expect 1 "$cxx" publish
    contains "$err" "error: the build failed"
    cd ..
    package mid low
    printf 'export module mid;\n' >mid/src/lib.cppm
    cd mid
    expect 1 "$cxx" publish
    contains "$err" "cxx.toml:6: error: a package with a 'path' or 'git' dependency cannot be published"
    sed -i.bak 's/^low = .*/low = "0.5"/' cxx.toml
    expect 1 "$cxx" publish
    contains "$err" "cxx.toml:6: error: dependency 'low' 0.5.0 is not in the repository"
}

# serve [directory [certificate]]: make $PWD/home/repo, or a directory next to `home`, available on a
# server, and use only that from now on. With a certificate, which has the key too, it is secure.
serve() {
    mkdir server
    (cd server && exec python3 "$tests/server.py" "../${1:-home/repo}" ${2:+"$2"}) &
    server=$!
    trap 'kill $server' EXIT
    while [ ! -e server/port ]; do
        kill -0 $server || fail "the server does not start"
        sleep 0.1
    done
    address=http${2:+s}://127.0.0.1:$(cat server/port)
    printf '[repository]\ndefault = "%s/"\n' "$address" >home/config.toml
}

# requested: the files that were requested since the last call, in alphabetical order
requested() {
    [ ! -e "$served/requests" ] || LC_ALL=C sort "$served/requests" | tr '\n' ' '
    rm -f "$served/requests"
}

test_remote_index() {
    own_home
    release low 0.1.0 1
    release mid 0.1.0 10 low 0.1
    program mid 0.1
    (cd app && expect 11 "$cxx" run && rm cxx.lock) || exit 1  # the packages are in the cache now
    serve
    served=$PWD/server
    cd app
    expect 11 "$cxx" run
    equal "$(requested)" "/index/low.toml /index/mid.toml "
    expect 11 "$cxx" run
    equal "$(requested)" ""

    # Another requirement needs the newest index, but only once.
    release_index=$CXX_HOME/repo/index/low.toml
    echo 'low = "0.1"' >>cxx.toml
    expect 11 "$cxx" run
    equal "$(requested)" "/index/low.toml /index/mid.toml "

    # A version that was yanked meanwhile
    sed -i.bak 's/^yanked = false/yanked = true/' "$release_index"
    expect 11 "$cxx" run
    rm cxx.lock
    expect 1 "$cxx" run
    contains "$err" "no published version of 'low' satisfies"
    mv "$release_index.bak" "$release_index"
    expect 11 "$cxx" run
    rm cxx.lock

    # The server has a problem, or is gone.
    requested >/dev/null
    echo 503 >"$served/status"
    expect 11 "$cxx" run
    contains "$err" "warning: cannot ask '$address' for new versions"
    contains "$err" "note: the server answered with status 503"
    for status in 403 302; do
        echo $status >"$served/status"
        rm -f cxx.lock
        expect 1 "$cxx" run
        contains "$err" "error: cannot download '$address/index/"
    done
    echo cut >"$served/status"
    expect 11 "$cxx" run
    contains "$err" "note: only a part of the file has arrived"
    rm "$served/status"

    # Other answers
    echo 'nonsense' >"$release_index"
    rm -f cxx.lock
    expect 1 "$cxx" run
    contains "$err" "$address/index/low.toml:1: error: "
    rm "$release_index"
    expect 1 "$cxx" run
    contains "$err" "package 'low', needed by 'app', is not in the repository"
    contains "$err" "note: the repository is '$address'"
    expect 1 "$cxx" publish
    contains "$err" "cannot publish in '$address'"

    kill $server
    wait $server
    trap - EXIT
    expect 11 "$cxx" run
    contains "$err" "warning: cannot ask"
    expect 11 "$cxx" run
    equal "$err" ""
    rm -r cxx.lock "$CXX_HOME/index"
    expect 1 "$cxx" run
    contains "$err" "error: cannot download '$address/index/"
}

test_remote_packages() {
    own_home
    release low 0.1.0 1
    release mid 0.1.0 10 low 0.1
    release extra_one 0.1.0 7
    printf '\n[target.linux.dependencies]\nextra_one = "0.1"\n[target.macos.dependencies]\nextra_one = "0.1"\n' >>mid/cxx.toml
    sed -i.bak 's/0.1.0/0.1.1/' mid/cxx.toml
    (cd mid && expect 0 "$cxx" publish) || exit 1
    program mid 0.1.1
    local_packages=$CXX_HOME/packages
    rm -rf "$local_packages"
    serve
    served=$PWD/server
    cd app
    expect 11 "$cxx" run
    contains "$err" "Downloading low 0.1.0"
    equal "$(requested)" "/index/extra_one.toml /index/low.toml /index/mid.toml \
/packages/extra_one/0.1.0.zip /packages/low/0.1.0.zip /packages/mid/0.1.1.zip "
    equal "$(ls "$local_packages/low" | wc -l | tr -d ' ')" 1  # and nothing temporary
    expect 11 "$cxx" run
    equal "$err$(requested)" ""

    # The result is the same as from a local repository.
    diff -r "$CXX_HOME/repo/packages/low/0.1.0" "$local_packages/low"/0.1.0-* || fail "other files"
    diff -r "$CXX_HOME/repo/packages/mid/0.1.1" "$local_packages/mid"/0.1.1-* || fail "other files"

    archive=$CXX_HOME/repo/packages/low/0.1.0.zip
    url=$address/packages/low/0.1.0.zip
    # broken <message> <note>: fetching `low` fails, and leaves nothing behind
    broken() {
        rm -rf "$local_packages/low"
        expect 1 "$cxx" build
        contains "$err" "error: $1"
        contains "$err" "note: $2"
        [ -z "$(ls "$local_packages/low")" ] || fail "a damaged package was kept"
    }
    zip_file() {
        python3 -c "import sys, zipfile
with zipfile.ZipFile(sys.argv[1], 'w') as z:
    for name in sys.argv[2:]: z.writestr(name, 'x')" "$archive" "$@"
    }
    zip_file low-0.1.0/cxx.toml
    broken "the files of 'low' 0.1.0 do not match the checksum in the index" "the package was damaged"
    zip_file low-0.1.0/../../outside
    broken "the archive of 'low' 0.1.0 is not allowed to contain 'low-0.1.0/../../outside'" "the path is not simple"
    zip_file /etc/passwd
    broken "the archive of 'low' 0.1.0 is not allowed to contain '/etc/passwd'" "everything must be in"
    echo "<html>" >"$archive"
    broken "the archive of 'low' 0.1.0 cannot be unpacked" "it is not a zip file"
    rm "$archive"
    mv "$CXX_HOME/repo/packages/low/0.1.0" hidden
    rm -rf "$local_packages/low"
    expect 1 "$cxx" build
    contains "$err" "$url: error: the files of 'low' 0.1.0 are missing in the repository"
    mv hidden "$CXX_HOME/repo/packages/low/0.1.0"
    echo cut >"$served/status"
    broken "cannot download '$url'" "only a part of the file has arrived"
    rm "$served/status"
    expect 11 "$cxx" run
}

test_without_network() {
    own_home
    release low 0.1.0 1
    release mid 0.1.0 10 low 0.1
    release util 0.1.0 100
    serve
    program mid 0.1
    printf '\n[dev-dependencies]\nutil = "0.1"\n' >>app/cxx.toml
    (cd app && expect 11 "$cxx" run) || exit 1
    contains "$(ls home/index/*)" "util.toml"  # the lock file covers [dev-dependencies] too
    [ ! -e home/packages/util ] || fail "fetched a package that is not needed"
    kill $server
    wait $server
    trap - EXIT

    # With a lock file, nothing is asked: there would be a warning.
    cd app
    rm -r build
    expect 11 "$cxx" run
    equal "$err" ""
    expect 11 "$cxx" run --release
    equal "$err" ""
    # A clean copy of the project, as on a build server with a filled cache
    mkdir ../copy
    cp -R cxx.toml cxx.lock src ../copy
    (cd ../copy && expect 11 "$cxx" run && equal "$err" "") || exit 1

    # A new project with packages that are in the cache: a warning, and only one.
    cd ..
    mv app first
    program low 0.1 mid 0.1
    cd app
    expect 12 "$cxx" run
    equal "$(echo "$err" | grep -c warning)" 1
    expect 12 "$cxx" run
    equal "$err" ""

    # Something that is not in the cache
    cd ../first
    mkdir examples
    echo 'import util;
int main() { return util::value(); }' >examples/e.cpp
    expect 1 "$cxx" run --example e
    contains "$err" "error: cannot download '$address/packages/util/0.1.0.zip'"
}

test_remote_failures() {
    own_home
    release low 0.1.0 1
    release low 0.1.1 2
    program low 0.1.1
    serve
    served=$PWD/server
    cd app

    # A problem that goes away
    echo "once 503" >"$served/status"
    expect 2 "$cxx" run
    equal "$(requested)" "/index/low.toml /index/low.toml /packages/low/0.1.1.zip "
    rm -r "$CXX_HOME/packages"
    echo "once cut" >"$served/status"
    expect 2 "$cxx" run
    equal "$(requested)" "/packages/low/0.1.1.zip /packages/low/0.1.1.zip "

    # What an interrupted attempt left
    directory=$(echo "$CXX_HOME"/packages/low/*)
    rm -r "$directory"
    mkdir -p "$directory.tmp/src"
    echo nonsense >"$directory.tmp/src/other.cpp"
    echo nonsense >"$directory.zip.tmp"
    expect 2 "$cxx" run
    equal "$(ls "$CXX_HOME/packages/low")" "$(basename "$directory")"

    # Two at the same time get it only once.
    cp -R . ../app2
    rm -r "$CXX_HOME/packages"
    requested >/dev/null
    "$cxx" build >../log1 2>&1 &
    first=$!
    (cd ../app2 && expect 0 "$cxx" build) || exit 1
    wait $first || fail "$(cat ../log1)"
    equal "$(requested)" "/packages/low/0.1.1.zip "

    # The server has lost a version that is in cxx.lock.
    rm -r "$CXX_HOME/index"
    cp "$CXX_HOME/repo/index/low.toml" ../low.toml
    sed '/^$/,$d' ../low.toml >"$CXX_HOME/repo/index/low.toml"
    expect 1 "$cxx" run
    contains "$err" "cxx.lock has 'low' 0.1.1, which is not in the repository"
    contains "$err" "note: the repository '$address' has 0.1.0"
    rm cxx.lock
    expect 1 "$cxx" run
    contains "$err" "no published version of 'low' satisfies 'app', which needs 0.1.1"
    # A version was replaced.
    sed 's/sha256:..../sha256:0000/' ../low.toml >"$CXX_HOME/repo/index/low.toml"
    cp ../app2/cxx.lock .
    expect 1 "$cxx" run
    contains "$err" "'low' 0.1.1 in the repository is not the same as in cxx.lock"
    cp ../low.toml "$CXX_HOME/repo/index/low.toml"
    expect 2 "$cxx" run
}

test_secure_server() {
    own_home
    release low 0.1.0 3
    program low 0.1
    for name in good other; do
        openssl req -x509 -newkey rsa:2048 -nodes -days 30 -subj "/CN=$name" -keyout $name.key -out $name.pem \
            -addext "subjectAltName=IP:127.0.0.1" 2>/dev/null || fail "no certificate"
    done
    cat good.pem good.key >both.pem
    serve home/repo "$PWD/both.pem"
    served=$PWD/server
    cd app
    unset CURL_CA_BUNDLE
    export SSL_CERT_FILE=$PWD/../good.pem

    # Nothing but the compiler and Ninja is needed.
    mkdir ../bin
    for program in clang++ clang-scan-deps ld.lld ninja; do
        path=$(command -v $program) || path=$(brew --prefix llvm 2>/dev/null)/bin/$program
        [ ! -x "$path" ] || ln -s "$path" ../bin/$program
    done
    expect 3 env PATH="$PWD/../bin:/usr/bin:/bin" "$cxx" run
    equal "$(requested)" "/index/low.toml /packages/low/0.1.0.zip "

    # A false server is not asked for anything, and there is no way around it: the index in the cache
    # would hide the problem.
    rm -r cxx.lock "$CXX_HOME/packages"
    for file in ../other.pem ../none.pem; do
        expect 1 env SSL_CERT_FILE=$file "$cxx" build
        equal "$(requested)" ""
    done
    contains "$err" "error: cannot make a secure connection to '$address'"
    contains "$err" "note: cannot read '../none.pem': file not found"
    expect 1 env SSL_CERT_FILE=../other.pem "$cxx" build
    contains "$err" "error: cannot download '$address/index/low.toml'"
    contains "$err" "the certificate is not signed by a known authority"
    expect 3 "$cxx" run
    equal "$(requested)" "/index/low.toml /packages/low/0.1.0.zip "
}

test_site() {
    own_home
    release low 0.1.0 1
    release mid 0.1.0 10 low 0.1
    mkdir "low/src/données"
    echo "é" >"low/src/données/é.txt"
    sed -i.bak 's/^version = .*/version = "0.1.1"/' low/cxx.toml
    (cd low && expect 0 "$cxx" publish) || exit 1
    expect 0 "$tests/../make-site.py" home/repo site
    contains "$out" "2 packages, 3 new archives"
    cp -R site first
    expect 0 "$tests/../make-site.py" home/repo site
    contains "$out" "2 packages, 0 new archives"
    rm -r site/packages
    sleep 1
    expect 0 "$tests/../make-site.py" home/repo site
    diff -r first site || fail "the archives are different"

    mv home/repo hidden
    serve site
    program mid 0.1 low 0.1.1
    (cd app && expect 12 "$cxx" run) || exit 1
    [ -e home/packages/low/0.1.1-*/src/données/é.txt ] || fail "a file is missing"

    echo "changed" >hidden/packages/low/0.1.0/cxx.toml
    rm site/packages/low/0.1.0.zip
    expect 1 "$tests/../make-site.py" hidden site
    contains "$err" "do not match the checksum"
    equal "$(ls site/packages/low)" "0.1.1.zip"
}

# The pages of the website show the manuals of the newest versions.
test_manuals() {
    own_home
    local make=$tests/../make-manuals.py
    package low
    package mid
    package top
    echo 'export module low;' >low/src/lib.cppm
    echo 'export module mid;' >mid/src/lib.cppm
    echo 'export module top;' >top/src/lib.cppm
    mkdir low/manual
    echo '<svg xmlns="http://www.w3.org/2000/svg"/>' >low/manual/picture.svg
    printf '# low\n\nThe first.\n\n![A picture](manual/picture.svg)\n' >low/README.md
    printf '# mid\n\nSee [low](../low/README.md#low) and [top](../top/README.md).\n\n<script>bad()</script>\n' >mid/README.md
    for name in low mid top; do
        (cd $name && expect 0 "$cxx" publish) || exit 1
    done
    expect 0 "$tests/../make-site.py" home/repo site
    expect 0 "$make" site
    contains "$out" "2 manuals of 3 packages"
    contains "$(cat site/index.html)" '<a href="manual/low/index.html"><code>low</code></a>'
    contains "$(cat site/index.html)" '<td><code>top</code></td>'       # without a manual
    contains "$(cat site/manual/low/index.html)" "The first."
    contains "$(cat site/manual/low/index.html)" 'src="manual/picture.svg"'
    cmp low/manual/picture.svg site/manual/low/manual/picture.svg || fail "the picture is different"
    contains "$(cat site/manual/mid/index.html)" 'href="../low/index.html#low"'
    contains "$(cat site/manual/mid/index.html)" 'href="../../index.html"'
    contains "$(cat site/manual/mid/index.html)" "&lt;script&gt;"
    case $(cat site/manual/mid/index.html) in *"<script"*) fail "HTML gets through" ;; esac

    # A new version without the picture, which is then yanked
    rm -r low/manual
    printf '# low\n\nThe second.\n' >low/README.md
    sed -i.bak 's/^version = .*/version = "0.1.10"/' low/cxx.toml
    rm low/cxx.toml.bak
    (cd low && expect 0 "$cxx" publish) || exit 1
    expect 0 "$tests/../make-site.py" home/repo site
    expect 0 "$make" site
    contains "$(cat site/manual/low/index.html)" "The second."
    [ ! -e site/manual/low/manual/picture.svg ] || fail "the old picture is still there"
    sed -i.bak '/0.1.10/,$s/yanked = false/yanked = true/' site/index/low.toml
    rm site/index/low.toml.bak
    expect 0 "$make" site
    contains "$(cat site/manual/low/index.html)" "The first."

    # A manual that is not allowed changes nothing.
    cp -R site before
    printf '# top\n\n[x](javascript:bad)\n' >top/README.md
    sed -i.bak 's/^version = .*/version = "0.1.1"/' top/cxx.toml
    rm top/cxx.toml.bak
    (cd top && expect 0 "$cxx" publish) || exit 1
    expect 0 "$tests/../make-site.py" home/repo site
    expect 1 "$make" site
    contains "$err" "error: the manual of top must not link to 'javascript:bad'"
    diff -r before/manual site/manual || fail "the pages have changed"
}

test_features() {
    package low
    printf '[features]\ndefault = ["one"]\none = []\ntwo = ["three"]\nthree = []\n' >>low/cxx.toml
    echo 'export module low;
#ifdef CXX_FEATURE_TWO
import :two;
#endif
int sum = 0
#ifdef CXX_FEATURE_ONE
    + 1
#endif
#ifdef CXX_FEATURE_TWO
    + two
#endif
#ifdef CXX_FEATURE_THREE
    + 4
#endif
    ;
export namespace low { int value() { return sum; } }' >low/src/lib.cppm
    printf 'export module low:two;\nint two = 2;\n' >low/src/two.cppm
    package mid
    echo 'low = { path = "../low", features = ["two"] }' >>mid/cxx.toml
    printf 'export module mid;\nimport low;\n' >mid/src/lib.cppm
    package app low
    printf '[features]\nextra = []\n' >>app/cxx.toml
    echo 'import low;
#ifdef CXX_FEATURE_EXTRA
int main() { return 20 + low::value(); }
#elifdef CXX_FEATURE_ONE
#error "the features of a dependency are not visible here"
#else
int main() { return 10 + low::value(); }
#endif' >app/src/main.cpp
    cd app
    expect 11 "$cxx" run
    expect 21 "$cxx" run --features extra
    sed -i.bak 's/^low = .*/&\nmid = { path = "..\/mid" }/' cxx.toml
    expect 17 "$cxx" run                    # `mid` enables `two`, and that enables `three`
    expect 1 "$cxx" build --features nothing
    contains "$err" "the package has no feature 'nothing'"
    sed -i.bak 's/"two"/"zwei"/' ../mid/cxx.toml
    expect 1 "$cxx" build
    contains "$err" "../mid/cxx.toml:6: error: package 'low' has no feature 'zwei'"
}

test_dependencies_for_one_system() {
    own_home
    release mac 0.1.0 20
    release lin 0.1.0 30
    release mid 0.1.0 5
    sed -i.bak 's/0.1.0/0.1.1/' mid/cxx.toml
    printf '[target.macos.dependencies]\nmac = "0.1"\n[target.linux.dependencies]\nlin = "0.1"\n' >>mid/cxx.toml
    printf 'module mid;\nimport mac;\nint mid::value() { return mac::value(); }\n' >mid/src/value.macos.cpp
    printf 'module mid;\nimport lin;\nint mid::value() { return lin::value(); }\n' >mid/src/value.linux.cpp
    printf 'export module mid;\nexport namespace mid { int value(); }\n' >mid/src/lib.cppm
    (cd mid && expect 0 "$cxx" publish) || exit 1
    program mid 0.1.1
    cd app
    if [ "$(uname)" = Darwin ]; then
        expect 20 "$cxx" run
        [ ! -e "$CXX_HOME/packages/lin" ] || fail "fetched a package for another system"
    else
        expect 30 "$cxx" run
        [ ! -e "$CXX_HOME/packages/mac" ] || fail "fetched a package for another system"
    fi
    # the lockfile is the same on both
    equal "$(locked)" "lin 0.1.0 mac 0.1.0 mid 0.1.1 "
}

test_profiles() {
    package low
    printf '[profile.debug]\nopt-level = 3\n' >>low/cxx.toml
    printf 'export module low;\n' >low/src/lib.cppm
    package app low
    printf '[profile.debug]\nopt-level = 1\ndebug = false\n' >>app/cxx.toml
    echo 'int main() {
#ifdef __OPTIMIZE__
    return 1;
#endif
}' >app/src/main.cpp
    cd app
    expect 1 "$cxx" run
    equal "$(grep -c -- ' -O1 ' build/debug/build.ninja)" 2
    equal "$(grep -c -- ' -g ' build/debug/build.ninja)" 0
    sed -i.bak '/opt-level/d; s/debug = false/debug = true/' cxx.toml
    expect 0 "$cxx" run
    equal "$(grep -c -- ' -O0 -g ' build/debug/build.ninja)" 2
}

test_examples() {
    greet
    mkdir greet/examples
    printf 'import greet;\nint main() { return greet::add(40, 2); }\n' >greet/examples/sum.cpp
    printf 'import test;\nint main(int argc, char**) { return argc; }\n' >greet/examples/args.cpp
    cd greet
    expect 42 "$cxx" run --example sum
    expect 42 "$cxx" run --release --example sum
    expect 3 "$cxx" run --example args -- a b   # may use [dev-dependencies]
    touch ../before
    expect 42 "$cxx" run --example sum
    [ ! build/example/sum -nt ../before ] || fail "another example has removed the results"
    expect 1 "$cxx" run --example nothing
    contains "$err" "the package has no example 'nothing'"
    contains "$err" "note: it has: args, sum"
    expect 1 "$cxx" run
    contains "$err" "the package is a library"
}

test_release() {
    own_home
    export GIT_CONFIG_GLOBAL=$PWD/gitconfig GIT_CONFIG_NOSYSTEM=1
    git config --global user.name test
    git config --global user.email test@example.com
    mkdir -p library/tool library/packages site
    cp -R "$tests/../release.py" "$tests/../make-site.py" "$tests/../make-manuals.py" "$tests/../site" library/tool
    echo 'directories = ["."]' >library/packages/workspace.toml
    local low mid release=$PWD/library/tool/release.py site=$PWD/site
    export CXX_TOOL=$cxx
    cd library/packages
    package low
    package mid
    echo 'low = "0.1"' >>mid/cxx.toml
    echo 'export module low;
export namespace low { int value() { return 1; } }' >low/src/lib.cppm
    echo 'export module mid;
import low;
export namespace mid { int value() { return low::value(); } }' >mid/src/lib.cppm
    touch low/LICENSE mid/LICENSE
    (cd .. && git init -q && git add . && git commit -qm one)
    (cd "$site" && git init -q)

    expect 0 "$release" check "$site"
    equal "$out" "All versions are right. New: low 0.1.0, mid 0.1.0"
    expect 0 "$release" site "$site"
    contains "$(cat "$site/index.html")" "<code>low</code>"
    equal "$(ls "$site/packages"/*)" "$site/packages/low:"$'\n'"0.1.0.zip"$'\n\n'"$site/packages/mid:"$'\n'"0.1.0.zip"
    expect 1 "$release" site "$site"
    contains "$err" "has changes that are not committed"
    (cd "$site" && git add . && git commit -qm one)
    expect 0 "$release" site "$site"
    equal "$out" "There is nothing new"
    expect 0 "$release" tag "$site"
    equal "$(git tag | tr '\n' ' ')" "low-0.1.0 mid-0.1.0 "
    expect 0 "$release" tag "$site"
    contains "$out" "0 new tags"

    # `mid` uses something new
    echo 'export namespace low { int more() { return 2; } }' >>low/src/lib.cppm
    sed -i.bak 's/low::value/low::more/' mid/src/lib.cppm
    rm mid/src/lib.cppm.bak
    expect 1 "$release" check "$site"
    contains "$err" "error: low has changed since 0.1.0 was published, and needs a new version"
    contains "$err" "error: 2 of 2 packages need another version"
    sed -i.bak 's/0.1.0/0.1.1/' low/cxx.toml mid/cxx.toml
    rm low/cxx.toml.bak mid/cxx.toml.bak
    git commit -qam two
    expect 1 "$release" site "$site"
    contains "$err" "error: mid needs the present version of 'low'"
    expect 0 "$release" prepare "$site"
    contains "$out" "mid 0.1.1 now needs low 0.1.1"
    contains "$(cat mid/cxx.toml)" 'low = "0.1.1"'
    git commit -qam three
    expect 0 "$release" site "$site"
    equal "$(ls "$site/packages/mid" | tr '\n' ' ')" "0.1.0.zip 0.1.1.zip "
    equal "$(cd "$site" && git status --porcelain | grep -c '^ M packages')" 0
    (cd "$site" && git add . && git commit -qm two)

    # An incompatible version goes on through the packages that use it.
    sed -i.bak 's/0.1.1/0.2.0/' low/cxx.toml
    sed -i.bak 's/^version = .*/version = "0.1.2"/' mid/cxx.toml
    rm low/cxx.toml.bak mid/cxx.toml.bak
    expect 1 "$release" prepare "$site"
    contains "$err" "error: mid 0.1.2 needs 'low' 0.2.0, which is incompatible with 0.1.1"
    sed -i.bak 's/0.1.2/0.2.0/' mid/cxx.toml
    rm mid/cxx.toml.bak
    expect 0 "$release" check "$site"

    # A mistake does not change the site.
    echo broken >>mid/src/lib.cppm
    git commit -qam four
    expect 1 "$release" site "$site"
    contains "$err" "error: 'cxx publish' has failed for mid:"
    equal "$(cd "$site" && git status --porcelain)" ""
}

# The library from the repository, as it is after a fresh clone.
test_published_library() {
    # <name>...: the packages with their present versions, as in cxx.lock
    present() {
        local name
        for name; do
            printf '%s %s ' "$name" "$(sed -n 's/^version = "\(.*\)"/\1/p' "$packages/$name/cxx.toml")"
        done
    }
    local io core
    io=$(present io) core=$(present core)
    io=${io#* } io=${io% } core=${core#* } core=${core% }
    own_home
    mkdir empty
    echo 'directories = ["empty"]' >workspace.toml
    expect 0 "$packages/publish.sh"
    contains "$out" "Published io $io"
    equal "$(grep -v "^Waiting for another cxx" <<<"$err")" ""  # all have a LICENSE
    expect 0 "$packages/publish.sh"
    contains "$out" "io $io is already published"
    expect 0 "$cxx" new hello
    cd hello
    expect 0 "$cxx" run
    equal "$out" "Hello, world!"
    equal "$(locked)" "$(present alloc core fmt io sys text)"
    # a panic in the library names the package, and not its place in ~/.cxx
    sed -i.bak 's/^io = .*/io = "0.1"\ncore = "0.1"/' cxx.toml
    printf 'import core;\nimport io;\nint main() { core::Option<int> x; return *x; }\n' >src/main.cpp
    expect 134 "$cxx" run
    equal "$err" "core-$core/src/option.cppm:$(grep -n 'auto&& operator\*' "$packages/core/src/option.cppm" | cut -d: -f1 | awk '{print $1+1}'): panic: the Option has no value"
    # an error of the compiler names the file in ~/.cxx, without ../../..
    printf 'import io;\nstruct No {};\nint main() { io::println("{}", No()); }\n' >src/main.cpp
    expect 1 "$cxx" run
    contains "$err" "$(printf '\n')$CXX_HOME/packages/io/$io-"
    case $err in *../*) fail "a relative path in: $err" ;; esac
}

# error <file> <text> <message>: write the file, and expect `cxx build` to fail
error() {
    echo "$2" >"$1"
    expect 1 "$cxx" build
    contains "$err" "$3"
}

test_add_and_remove() {
    own_home
    release low 0.1.0 1
    release low 0.1.2 2
    release high 0.1.0 10 low 0.1
    release low 0.2.0 3
    package app
    echo 'int main() {}' >app/src/main.cpp
    echo '# the end' >>app/cxx.toml
    cp app/cxx.toml original.toml
    cd app/src
    # The newest version, and all files that it needs
    expect 0 "$cxx" add low
    equal "$out" "Added low 0.2 to [dependencies]"
    contains "$(cat ../cxx.toml)" $'[dependencies]\nlow = "0.2"\n# the end'
    cd ..
    equal "$(locked)" "low 0.2.0 "
    expect 0 "$cxx" add low
    equal "$out" "low is already in [dependencies]"

    # It does not fit to the others, so nothing changes.
    cp cxx.toml before.toml
    expect 1 "$cxx" add high
    contains "$err" "'low'"
    equal "$(cat cxx.toml)" "$(cat before.toml)"
    expect 0 "$cxx" add low@0.1.2 high
    equal "$out" $'Changed low from 0.2 to 0.1.2\nAdded high 0.1 to [dependencies]'
    printf 'import high;\nimport low;\nint main() { return high::value() + low::value(); }\n' >src/main.cpp
    expect 14 "$cxx" run

    expect 1 "$cxx" add lwo
    contains "$err" "error: there is no package 'lwo' in '$CXX_HOME/repo'"
    expect 1 "$cxx" add low@0.3
    contains "$err" "no published version of 'low' satisfies 0.3"
    contains "$err" "note: the newest version is 0.2.0"
    expect 1 "$cxx" add low@new
    contains "$err" "'new' is not a version such as '0.1'"
    expect 1 "$cxx" add app
    contains "$err" "a package cannot depend on itself"

    expect 0 "$cxx" remove low high
    equal "$out" $'Removed low\nRemoved high'
    equal "$(cat cxx.toml)" "$(cat ../original.toml)"
    expect 1 "$cxx" remove low
    contains "$err" "error: 'low' is not a dependency"
    expect 2 "$cxx" add

    expect 0 "$cxx" add --dev low
    equal "$out" "Added low 0.2 to [dev-dependencies]"
    expect 1 "$cxx" add low
    contains "$err" "'low' is in [dev-dependencies]"
    expect 0 "$cxx" remove low

    # A member of a workspace does not have to be published.
    cd ..
    package near
    echo 'export module near;' >near/src/lib.cppm
    echo 'directories = ["."]' >workspace.toml
    cd app
    expect 0 "$cxx" add near
    equal "$out" "Added near 0.1 to [dependencies]"
}

test_update() {
    own_home
    release low 0.1.0 1
    release mid 0.1.0 10 low 0.1
    release far 0.1.0 100
    program low 0.1 mid 0.1 far 0.1
    cd app
    sed -i.bak 's/^low = .*/low = "0.1"  # the lowest/' cxx.toml
    printf '\n[dev-dependencies]\nlow = "0.1.0"\n' >>cxx.toml
    expect 112 "$cxx" run
    expect 0 "$cxx" update
    equal "$out" "Nothing to update"

    cd ..
    release low 0.1.2 2
    release low 0.1.3 3
    release mid 0.1.1 20 low 0.1.2
    release far 0.1.1 200
    release far 0.2.0 300
    cd app
    # A new version alone changes nothing.
    expect 112 "$cxx" run
    expect 0 "$cxx" update mid
    equal "$out" "Updated mid from 0.1 to 0.1.1"
    equal "$(locked)" "far 0.1.0 low 0.1.2 mid 0.1.1 "
    expect 124 "$cxx" run
    expect 0 "$cxx" update
    equal "$out" $'Updated low from 0.1 to 0.1.3\nUpdated far from 0.1 to 0.1.1\nfar 0.2.0 is incompatible; \'cxx add far@0.2\' changes to it'
    contains "$(cat cxx.toml)" 'low = "0.1.3"  # the lowest'
    contains "$(cat cxx.toml)" $'[dev-dependencies]\nlow = "0.1.3"'
    expect 226 "$cxx" run

    # A version that is yanked is not used.
    cd ..
    release low 0.1.4 4
    awk '/^version/ { last = /0.1.4/ } last { sub("yanked = false", "yanked = true") } 1' \
        "$CXX_HOME/repo/index/low.toml" >low.toml
    contains "$(cat low.toml)" "yanked = true"
    cp low.toml "$CXX_HOME/repo/index/low.toml"
    cd app
    expect 0 "$cxx" update low
    equal "$out" "Nothing to update"

    # The new version of `mid` does not fit to the others, so nothing changes.
    cd ..
    release low 0.2.0 5
    release mid 0.1.2 30 low 0.2
    cd app
    cp cxx.toml before.toml
    expect 1 "$cxx" update mid
    contains "$err" "'low'"
    equal "$(cat cxx.toml)" "$(cat before.toml)"
    expect 1 "$cxx" update other
    contains "$err" "'other' is not a dependency"
}

test_tree() {
    own_home
    release low 0.1.0 1
    release low 0.1.1 2
    release mid 0.1.0 10 low 0.1.1
    release check 0.1.0 0 mid 0.1
    package near
    echo 'export module near;' >near/src/lib.cppm
    program low 0.1 mid 0.1
    echo 'near = { path = "../near" }' >>app/cxx.toml
    cd app
    expect 0 "$cxx" add check --dev
    # There are no tests yet.
    expect 0 "$cxx" tree
    equal "$out" "app 0.1.0
├── low 0.1.1 (asks for 0.1)
├── mid 0.1.0
│   └── low 0.1.1
├── near 0.1.0 (../near)
└── check 0.1.0 (for tests)
    └── mid 0.1.0 (see above)"
    expect 0 "$cxx" tree low
    equal "$out" "low 0.1.1
├── mid 0.1.0 (asks for 0.1.1)
│   ├── check 0.1.0 (asks for 0.1)
│   │   └── app 0.1.0 (asks for 0.1, for tests)
│   └── app 0.1.0 (asks for 0.1)
└── app 0.1.0 (asks for 0.1)"
    expect 1 "$cxx" tree other
    equal "$err" "error: the package 'other' is not used"
}

test_check_and_clean() {
    own_home
    package app
    printf '\n[dev-dependencies]\ntest = "0.1"\n' >>app/cxx.toml
    printf 'export module app;\nexport namespace app { int one() { return 1; } }\n' >app/src/lib.cppm
    printf 'import app;\nint main() { return app::one(); }\n' >app/src/main.cpp
    mkdir app/tests app/examples
    printf 'import app;\nimport test;\nstatic test::Case one{"one", [] { test::equal(app::one(), 1); }};\n' >app/tests/two.cpp
    printf 'import app;\nint main() { return app::one() + 1; }\n' >app/examples/more.cpp
    cd app
    expect 0 "$cxx" check
    contains "$out" "Checking examples/more.cpp"
    contains "$out" "Checking tests/two.cpp"
    contains "$out" "Checking src/main.cpp"
    [ -z "$(ls build | grep -v '^check$' | grep -v '^compile_commands.json$')" ] || fail "$(ls build)"
    understood examples/more.cpp
    understood tests/two.cpp
    expect 0 "$cxx" check
    contains "$out" "no work to do"

    # The errors in all files, and not only the first
    echo 'int main() { return wrong1; }' >src/main.cpp
    echo 'int main() { return wrong2; }' >examples/more.cpp
    echo 'static int two = wrong3;' >tests/two.cpp
    expect 1 "$cxx" check
    for name in wrong1 wrong2 wrong3; do
        contains "$out$err" "use of undeclared identifier '$name'"
    done
    contains "$err" "error: the check failed"
    # Tests are not necessary.
    rm -r tests examples
    echo 'int main() {}' >src/main.cpp
    expect 0 "$cxx" check

    # It also works if nothing else does.
    echo nonsense >cxx.toml
    cd src
    expect 0 "$cxx" clean
    equal "$(ls ..)" "$(printf 'cxx.toml\nsrc')"
    expect 0 "$cxx" clean
}

# release_program <name> <version> <text>: publish a program that needs `low` and prints a text
release_program() {
    package "$1"
    sed -i.bak "s/^version = .*/version = \"$2\"/" "$1/cxx.toml"
    printf 'low = "0.1"\nio = "0.1"\n' >>"$1/cxx.toml"
    printf 'import io;\nimport low;\nint main() { io::println("%s {}", low::value()); }\n' "$3" >"$1/src/main.cpp"
    # The author has a workspace, which means nothing to others.
    echo 'directories = ["../nowhere"]' >"$1/workspace.toml"
}

test_install() {
    own_home
    expect 0 "$packages/publish.sh"
    release low 0.1.0 1
    release_program hello 0.1.0 first
    mkdir nowhere
    (cd hello && expect 0 "$cxx" publish) || exit 1
    release_program hello 0.1.1 second
    (cd hello && expect 0 "$cxx" publish) || exit 1
    release_program hello 0.2.0 third
    (cd hello && expect 0 "$cxx" publish) || exit 1
    rm -r hello nowhere

    # It works everywhere, and not only in a package.
    mkdir empty
    cd empty
    expect 0 "$cxx" install hello@0.1
    contains "$out" "Installed hello 0.1.1 in '$CXX_HOME/bin'"
    contains "$err" "warning: '$CXX_HOME/bin' is not in PATH"
    expect 0 "$CXX_HOME/bin/hello"
    equal "$out" "second 1"
    expect 0 env PATH="$PATH:$CXX_HOME/bin" "$cxx" install hello
    contains "$out" "Installed hello 0.2.0"
    equal "$err" ""
    expect 0 "$CXX_HOME/bin/hello"
    equal "$out" "third 1"
    # Nothing is left, here or there.
    equal "$(ls)" ""
    equal "$(ls "$CXX_HOME/install")" $'lock\nworkspace.toml'
    equal "$(ls "$CXX_HOME/packages/hello/"*)" "$(ls "$CXX_HOME/packages/hello/"* | grep -v 'build\|cxx.lock')"

    expect 1 "$cxx" install low
    contains "$err" "error: 'low' is a library, so there is no program to install"
    expect 1 "$cxx" install helo
    contains "$err" "there is no package 'helo'"
    expect 1 "$cxx" install hello@0.3
    contains "$err" "no published version of 'hello' satisfies 0.3"
    # The old one stays.
    expect 0 "$CXX_HOME/bin/hello"
}

test_killed() {
    own_home
    package app
    printf '\n[dev-dependencies]\ntest = "0.1"\n' >>app/cxx.toml
    printf 'export module app;\n' >app/src/lib.cppm
    mkdir app/tests
    printf 'import test;\nstatic test::Case crash{"crash", [] { volatile int* p = nullptr; (void)*p; }};\n' >app/tests/crash.cpp
    cd app
    expect 139 "$cxx" test
    contains "$err" "error: the program was killed by signal 11"
}

test_sanitizers() {
    own_home
    package app
    printf 'alloc = "0.1"\ncore = "0.1"\nenv = "0.1"\nio = "0.1"\n\n[dev-dependencies]\ntest = "0.1"\n' >>app/cxx.toml
    cat >app/src/main.cpp <<'EOF'
import alloc;
import core;
import env;
import io;

int main() {
    core::Str what = env::arguments()[0];
    if (what == "overflow") {
        int big = core::max_of<int>;
        big += static_cast<int>(what.size());
        io::println("{}", big);
    } else if (what == "heap") {
        int* p = new int(5);
        delete p;
        io::println("{}", *p);
    }
    io::println("end");
}
EOF
    mkdir app/tests
    cat >app/tests/sum.cpp <<'EOF'
import core;
import test;

static test::Case sum{"sum", [] {
    volatile int big = core::max_of<int>;
    big = big + 1;
}};
EOF
    cd app
    expect 0 "$cxx" run --sanitize undefined -- fine
    equal "$out" "end"
    [ -e build/debug-undefined/app ] || fail "$(ls build)"
    [ ! -e build/compile_commands.json ] || fail "the editor should not see this build"
    # Without the option nobody notices.
    expect 0 "$cxx" run -- overflow
    expect 0 "$cxx" run -- heap
    expect 0 "$cxx" test
    if [ "$(uname)" = Linux ]; then
        expect 1 "$cxx" test --sanitize undefined
        contains "$err" "error: the program did something undefined, and was stopped"
        expect 1 "$cxx" run --sanitize undefined -- overflow
        contains "$err" "error: the program did something undefined, and was stopped"
        expect 1 "$cxx" build --sanitize address
        contains "$err" "error: the sanitizer 'address' does not work on Linux"
        return
    fi
    expect 134 "$cxx" test --sanitize undefined
    contains "$err" "tests/sum.cpp:6:15: runtime error: signed integer overflow"
    expect 134 "$cxx" run --sanitize undefined -- overflow
    contains "$err" "src/main.cpp:10:13: runtime error: signed integer overflow"
    expect 134 "$cxx" run --sanitize address,undefined -- heap
    contains "$err" "AddressSanitizer: heap-use-after-free"
    contains "$err" "main.cpp:15"
    expect 0 "$cxx" run --release --sanitize thread -- fine
}

test_builds_at_once() {
    export CXX_SHARED=0  # test_shared_at_once has shared results
    own_home
    package app
    printf 'io = "0.1"\n\n[dev-dependencies]\ntest = "0.1"\n' >>app/cxx.toml
    printf 'export module app;\nexport namespace app { int one() { return 1; } }\n' >app/src/lib.cppm
    printf 'import app;\nimport io;\nint main() { io::println("{}", app::one()); }\n' >app/src/main.cpp
    mkdir app/tests
    printf 'import app;\nimport test;\nstatic test::Case one{"one", [] { test::equal(app::one(), 1); }};\n' >app/tests/one.cpp
    cd app
    local i pids=
    for i in 1 2 3 4; do
        "$cxx" run >../run$i 2>&1 &
        pids="$pids $!"
        "$cxx" test >../test$i 2>&1 &
        pids="$pids $!"
    done
    for i in $pids; do
        wait "$i" || fail "$(cat ../run? ../test?)"
    done
    for i in 1 2 3 4; do
        equal "$(tail -1 ../run$i)" "1"
        equal "$(tail -1 ../test$i)" "1 passed, 0 failed"
    done
    # None has lost what the other wrote for editors.
    contains "$(cat build/compile_commands.json)" '"file": "tests/one.cpp"'
    contains "$(cat build/compile_commands.json)" '"file": "src/main.cpp"'

    # Somebody else builds.
    python3 -c 'import fcntl, os, time
file = open("build/debug/.lock")
fcntl.flock(file, fcntl.LOCK_EX)
open("../locked", "w")
for i in range(600):
    if os.path.exists("../end"):
        break
    time.sleep(0.05)' &
    for i in $(seq 200); do [ -e ../locked ] || sleep 0.05; done
    "$cxx" build >../waiting 2>&1 &
    pids=$!
    for i in $(seq 200); do [ -s ../waiting ] || sleep 0.05; done
    equal "$(cat ../waiting)" "Waiting for another cxx, which uses 'build/debug'"
    # Another directory is free.
    expect 0 "$cxx" test
    touch ../end
    wait "$pids" || fail "$(cat ../waiting)"
    contains "$(cat ../waiting)" "no work to do"

    # What clean removes, others make again.
    "$cxx" build >../one 2>&1 &
    pids=$!
    expect 0 "$cxx" clean
    wait "$pids" || fail "$(cat ../one)"
    expect 0 "$cxx" run
}

# members <value>: a workspace with the libraries `low` and `mid`, and the programs `one` and `two`,
# which return the value and use both. Nobody else has their results.
members() {
    mkdir -p members
    (
        cd members || exit 1
        package low
        printf 'export module low;\nexport import :part;\n' >low/src/lib.cppm
        printf 'export module low:part;\nexport namespace low { int value(); }\n' >low/src/part.cppm
        printf 'module low;\nint low::value() { return %s; }\n' "$1" >low/src/value.cpp
        package mid
        echo 'low = "0.1"' >>mid/cxx.toml
        printf 'export module mid;\nimport low;\nexport namespace mid { inline int value() { return low::value(); } }\n' >mid/src/lib.cppm
    ) || exit 1
    echo 'directories = ["members"]' >workspace.toml
    local name
    for name in one two; do
        package $name
        echo 'mid = "0.1"' >>$name/cxx.toml
        printf 'import mid;\nint main() { return mid::value(); }\n' >$name/src/main.cpp
    done
}

test_shared_results() {
    own_home
    members 5
    cd one
    expect 0 "$cxx" build
    equal "$(compiled)" "low/src/lib.cppm low/src/part.cppm low/src/value.cpp mid/src/lib.cppm src/main.cpp "
    equal "$(ls build/debug/obj)" one
    expect 0 "$cxx" build
    contains "$out" "no work to do"
    expect 5 build/debug/one

    # The other programs and the package itself have nothing to do but their own files.
    cd ../two
    expect 0 "$cxx" build
    equal "$(compiled)" "src/main.cpp "
    expect 5 build/debug/two
    cd ../members/low
    expect 0 "$cxx" build
    contains "$out" "no work to do"
    cd ../../two
    expect 0 "$cxx" build --release
    contains "$out" "Compiling low/src/part.cppm"

    # A change reaches everybody, and is compiled once. The old result stays, since others may use
    # it.
    (cd .. && members 6)
    cd ../one
    expect 6 "$cxx" run
    cd ../two
    expect 0 "$cxx" build
    equal "$(compiled)" ""
    expect 6 build/debug/two
    cd ../members/low
    equal "$(ls build/debug/obj/low/value-*.done | wc -l | tr -d ' ')" 2

    # After a month it goes, when something is compiled there.
    old=$(ls -t build/debug/obj/low/value-*.done | tail -1)
    touch -t 202001010000 "${old%.done}".*
    (cd ../.. && members 7)
    expect 0 "$cxx" build
    [ ! -e "$old" ] && [ ! -e "${old%.done}.o" ] || fail "an old result is left"
    equal "$(ls build/debug/obj/low/value-*.done | wc -l | tr -d ' ')" 2

    # Results that were used long ago are still good, and somebody uses them again now.
    touch -t 202001010000 build/debug/obj/low/* ../mid/build/debug/obj/mid/*
    cd ../../two
    expect 0 "$cxx" build
    equal "$(compiled)" ""
    cd ../members/low
    equal "$(find build/debug/obj/low -name 'value-*.done' -mtime -1 | wc -l | tr -d ' ')" 1

    # A result without its marker may be a part of one.
    for file in build/debug/obj/low/part-*.pcm; do echo broken >"$file"; done
    rm build/debug/obj/low/part-*.done
    cd ../../one
    expect 7 "$cxx" run

    # Without sharing everything is compiled, into the project.
    cd ../two
    expect 0 env CXX_SHARED=0 "$cxx" build
    contains "$out" "Compiling low/src/part.cppm"
    equal "$(ls build/debug/obj | tr '\n' ' ')" "low mid two "
    expect 7 build/debug/two

    # The same if the directory of the member cannot be written.
    if [ "$(id -u)" != 0 ]; then
        rm -rf build ../members/low/build
        chmod a-w ../members/low
        expect 7 "$cxx" run
        chmod u+w ../members/low
        [ -d build/debug/obj/low ] || fail "no results in the project"
    fi

    # ~/.cxx has only sources.
    equal "$(find "$CXX_HOME" -name '*.o' -o -name '*.pcm' -o -name '*.done')" ""
}

test_shared_after_failure() {
    own_home
    members 5
    echo 'int wrong() { return x; }' >>members/low/src/value.cpp
    cd one
    expect 1 "$cxx" build
    contains "$out" "low/src/value.cpp:3:"
    equal "$(find ../members -name 'value-*.done')" ""
    cd ..
    members 5
    cd two
    expect 0 "$cxx" build
    # What could be compiled is not compiled again.
    contains "$(compiled)" "low/src/value.cpp "
    case $(compiled) in *part.cppm*) fail "part.cppm was compiled again" ;; esac
    expect 5 build/debug/two
    cd ../one
    expect 5 "$cxx" run
}

test_shared_at_once() {
    own_home
    members 5
    local i name pids=
    for i in 1 2; do
        for name in one two members/low members/mid; do
            (cd $name && exec "$cxx" build) >"log-$i-$(basename $name)" 2>&1 &
            pids="$pids $!"
            (cd $name && exec "$cxx" build --release) >"log-$i-$(basename $name)-release" 2>&1 &
            pids="$pids $!"
        done
    done
    for i in $pids; do
        wait "$i" || fail "$(cat log-*)"
    done
    expect 5 one/build/debug/one
    expect 5 two/build/release/two
    # Each file was compiled once for each profile.
    equal "$(cat log-* | grep -c 'Compiling low/src/part.cppm\|Compiling src/part.cppm')" 2
}

# understood <file> [fails]: what clangd, the program behind many editors, says about a file
understood() {
    local result=succeeds
    # next to the compiler, with the same suffix, such as clangd-23
    clangd=$(grep -o '"arguments": \["[^"]*' build/compile_commands.json | head -1 | cut -d'"' -f4)
    clangd=${clangd/%clang++*/clangd${clangd##*clang++}}
    if [ ! -x "$clangd" ]; then
        echo "$clangd is not installed, so $1 is not checked" >&2
        return
    fi
    err=$("$clangd" --check="$PWD/$1" 2>&1) || result=fails
    [ "$result" = "${2:-succeeds}" ] || fail "clangd $result for $1"$'\n'"$err"
}

test_editor() {
    own_home
    package num
    printf 'export module num;\nexport namespace num { int one() { return 1; } }\n' >num/src/lib.cppm
    package app num
    printf 'import num;\nint main() { return num::one() - 1; }\n' >app/src/main.cpp
    cd app
    expect 0 "$cxx" build
    understood src/main.cpp
    contains "$(cat build/compile_commands.json)" '"file": "../num/src/lib.cppm"'

    # An error in a module: the files that import it still have the last good one.
    printf 'export module num;\nexport namespace num { int one() { return 1 } }\n' >../num/src/lib.cppm
    expect 1 "$cxx" build
    understood src/main.cpp
    printf 'export module num;\nexport namespace num { int won() { return 1; } }\n' >../num/src/lib.cppm
    expect 1 "$cxx" build
    understood src/main.cpp fails
    [ ! -x "$clangd" ] || contains "$err" "no member named 'one' in namespace 'num'"
}

test_manifest_errors() {
    expect 1 "$cxx" build
    contains "$err" "error: there is no cxx.toml in this directory or above it"
    package app
    echo 'int main() {}' >app/src/main.cpp
    cd app
    local start=$'[package]\nname = "app"\nversion = "0.1.0"'
    error cxx.toml "$start"$'\nlicence = "MIT"' "cxx.toml:4: error: unknown key 'licence' in [package]"
    error cxx.toml "$start"$'\n[dependencies]\nnothing = "0.1"' "cxx.toml:5: error: package 'nothing', needed by 'app', is not in the repository"
    error cxx.toml "$start"$'\n[dependencies]\nio = {path = "../io"}' "cxx.toml:5: error: dependency 'io': cannot open"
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
    contains "$err" "is version 18, but 21 or later is needed"
}

# An error is easy to find, and the command can be repeated.
test_compile_error() {
    expect 0 "$cxx" new hello
    cd hello
    echo 'int f() { return wrong; }' >>src/main.cpp
    expect 1 "$cxx" build
    contains "$out" "src/main.cpp:6:18: error: "
    shown=$(echo "$out" | grep -v '^\[')  # without the progress
    [ ${#shown} -lt 600 ] || fail "too much output: $shown"
    command=$(echo "$out" | grep '@build/debug/obj/hello/main-.*rsp$')
    expect 1 sh -c "$command"
    contains "$err" "use of undeclared identifier 'wrong'"  # with colors around it
    sed -i.bak '$d' src/main.cpp
    expect 0 "$cxx" build
    [ -z "$(ls build/debug/obj/hello/*.rsp 2>/dev/null)" ] || fail "an old file with arguments is left"
}

test_unusual_directory_name() {
    mkdir "it's a \$dir: #1"
    cd "it's a \$dir: #1"
    make_app
    cd app
    expect 18 "$cxx" run
}

# Each test runs in a process of its own, which is this script with `--one`.
if [ "${1:-}" = --one ]; then
    tmp=$all/$2
    mkdir "$tmp" "$tmp/work"
    SECONDS=0
    (cd "$tmp/work" && $2 && touch "$tmp/passed") >"$tmp/log" 2>&1
    [ -z "${TIMES:-}" ] || echo "$SECONDS s $2"
    exit 0
fi

export all
all=$(mktemp -d) || exit 1
trap 'rm -rf "${all:?}"' EXIT
# The tests have their own ~/.cxx, and use the library packages in their current state.
export CXX_HOME=$all/home CXX_TOOL=$cxx
local_repository
printf 'directories = ["%s"]\n' "$packages" >"$all/workspace.toml"

names=$(declare -F | sed -n 's/^declare -f \(test_.*\)/\1/p' | grep -- "${1:-}")
# They share the results of the library packages. Make them first, so that no test has to wait for
# another one, and says so.
if [ "$(echo "$names" | wc -l)" -gt 1 ]; then
    mkdir "$all/first"
    (
        cd "$all/first" && package app && cd app && mkdir tests
        printf '\n[dev-dependencies]\ntest = "0.1"\n' >>cxx.toml
        sed -i.bak 's/^\[dependencies\]$/&\nio = "0.1"\nenv = "0.1"/' cxx.toml
        echo 'int main() {}' >src/main.cpp
        echo 'import test;' >tests/a.cpp
        "$cxx" test && "$cxx" test --release
    ) >"$all/first/log" 2>&1 || { cat "$all/first/log"; exit 1; }
fi
# As many at a time as there are processors, but at least 6, because some only wait. They have their
# own files, so they cannot disturb each other.
processors=$(getconf _NPROCESSORS_ONLN)
echo "$names" | xargs -P $((processors > 6 ? processors : 6)) -n 1 bash tests/e2e.sh --one

count=0 failed=0
for name in $names; do
    count=$((count + 1))
    [ ! -e "$all/$name/passed" ] || continue
    echo "FAILED $name"
    cat "$all/$name/log"
    failed=$((failed + 1))
done
echo "$count end-to-end tests, $failed failed"
[ $failed = 0 ] && [ $count != 0 ]
