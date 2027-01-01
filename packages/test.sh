#!/bin/bash
# Run `cxx test` in every package, several at a time, and then its examples. An example passes
# if it ends with status 0.
#
#   packages/test.sh [--release]
#
# Shows only the summary of packages that pass. CXX_TOOL selects the cxx program.
set -u
cd "$(dirname "$0")" || exit 1
cxx=${CXX_TOOL:-$PWD/../tool/build/cxx}

logs=$(mktemp -d) || exit 1
trap 'rm -rf "${logs:?}"' EXIT

# check <package> [--release]
check() {
    local name=$1 example
    shift
    cd "$name" && "$cxx" test "$@" || return
    tail -1 "$logs/$name" >"$logs/$name.summary"
    for example in examples/*.cpp; do
        [ -e "$example" ] || continue
        "$cxx" run "$@" --example "$(basename "$example" .cpp)" </dev/null || return
    done
    touch "$logs/$name.passed"
}

count=0
for manifest in */cxx.toml; do
    name=$(dirname "$manifest")
    check "$name" "$@" >"$logs/$name" 2>&1 &
    count=$((count + 1))
    [ $((count % 4)) != 0 ] || wait
done
wait

status=0
for manifest in */cxx.toml; do
    name=$(dirname "$manifest")
    if [ -e "$logs/$name.passed" ]; then
        echo "$name: $(cat "$logs/$name.summary")"
    else
        status=1
        echo "$name: FAILED"
        cat "$logs/$name"
    fi
done
exit $status
