#!/bin/bash
# Run `cxx test` in every package, several at a time.
#
#   packages/test.sh [--release]
#
# Shows only the summary of packages that pass. CXX_TOOL selects the cxx program.
set -u
cd "$(dirname "$0")" || exit 1
cxx=${CXX_TOOL:-$PWD/../tool/build/cxx}

logs=$(mktemp -d) || exit 1
trap 'rm -rf "${logs:?}"' EXIT
count=0
for manifest in */cxx.toml; do
    name=$(dirname "$manifest")
    (cd "$name" && "$cxx" test "$@" && touch "$logs/$name.passed") >"$logs/$name" 2>&1 &
    count=$((count + 1))
    [ $((count % 4)) != 0 ] || wait
done
wait

status=0
for manifest in */cxx.toml; do
    name=$(dirname "$manifest")
    if [ -e "$logs/$name.passed" ]; then
        echo "$name: $(tail -1 "$logs/$name")"
    else
        status=1
        echo "$name: FAILED"
        cat "$logs/$name"
    fi
done
exit $status
