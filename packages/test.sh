#!/bin/bash
# Run `cxx test` in every package here, in tool/ and in examples/, several at a time, and then
# its examples. An example passes if it ends with status 0.
#
#   packages/test.sh [--release] [--sanitize address,undefined]
#
# Shows only the summary of packages that pass. CXX_TOOL selects the cxx program.
set -u
cd "$(dirname "$0")" || exit 1
cxx=${CXX_TOOL:-$PWD/../tool/build/cxx}

# check <package> <directory> [--release]
check() {
    local name=$1 example
    cd "$2" || return
    shift 2
    "$cxx" test "$@" || return
    tail -1 "$logs/$name" >"$logs/$name.summary"
    for example in examples/*.cpp; do
        [ -e "$example" ] || continue
        "$cxx" run "$@" --example "$(basename "$example" .cpp)" </dev/null || return
    done
    touch "$logs/$name.passed"
}

# One package, in a process of its own, which is this script with `--one <directory>`.
if [ "${1:-}" = --one ]; then
    directory=$2
    shift 2
    name=$(basename "$directory")
    check "$name" "$directory" "$@" >"$logs/$name" 2>&1
    exit 0
fi

logs=$(mktemp -d) || exit 1
trap 'rm -rf "${logs:?}"' EXIT
export logs CXX_TOOL=$cxx

# All packages share the results of the library. `http` needs most of it, so build it first, with all
# processors. The others would only wait for it. If this fails, its tests show the error.
(cd http && "$cxx" build "$@") >/dev/null 2>&1
# Those that take longest come first.
{
    printf '%s\n' tls crypto http ../tool
    for manifest in */cxx.toml ../examples/*/cxx.toml; do
        case $manifest in
        tls/* | crypto/* | http/*) ;;
        *) dirname "$manifest" ;;
        esac
    done
} | xargs -P 4 -I '{}' ./test.sh --one '{}' "$@"

status=0
for manifest in */cxx.toml ../tool/cxx.toml ../examples/*/cxx.toml; do
    directory=$(dirname "$manifest")
    name=$(basename "$directory")
    if [ -e "$logs/$name.passed" ]; then
        echo "$name: $(cat "$logs/$name.summary")"
    else
        status=1
        echo "$name: FAILED"
        cat "$logs/$name"
    fi
done
exit $status
