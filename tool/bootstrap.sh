#!/bin/sh
# Build the cxx tool with an existing C++23 compiler and its standard library.
#
#   tool/bootstrap.sh          build tool/build/cxx
#   tool/bootstrap.sh test     build it, then build and run the unit tests
#
# Set CXX to choose the compiler.
set -eu
cd "$(dirname "$0")/stage0"

CXX=${CXX:-c++}
# The new standard library has no exceptions or RTTI, so neither does the tool.
FLAGS="-std=c++23 -O1 -g -Wall -Wextra -fno-exceptions -fno-rtti"
mkdir -p ../build/obj

# Compile all the given files at once. Sets $objects to the results.
compile() {
    objects=
    pids=
    for file; do
        object=../build/obj/$(basename "$file" .cpp).o
        # shellcheck disable=SC2086
        $CXX $FLAGS -Isrc -c "$file" -o "$object" &
        pids="$pids $!"
        objects="$objects $object"
    done
    for pid in $pids; do
        wait "$pid" || failed=1
    done
    [ -z "${failed:-}" ] || exit 1
}

compile src/*.cpp
# shellcheck disable=SC2086
$CXX $objects -o ../build/cxx

if [ "${1:-}" = test ]; then
    # The tests have their own main().
    tool_objects=$(echo "$objects" | sed 's| \.\./build/obj/main\.o||')
    compile tests/*.cpp
    # shellcheck disable=SC2086
    $CXX $tool_objects $objects -o ../build/unit-tests
    # An empty place instead of ~/.cxx, which the tests must not touch.
    CXX_HOME=$(cd ../build && pwd)/test-home ../build/unit-tests
fi
