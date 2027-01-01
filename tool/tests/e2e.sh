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
