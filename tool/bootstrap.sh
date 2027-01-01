#!/bin/sh
# Build the cxx tool on a machine that has only a C++23 compiler, LLVM and Ninja.
#
#   tool/bootstrap.sh          build tool/build/cxx
#   tool/bootstrap.sh check    also let the result build itself, here and elsewhere, and compare
#
# Stage 0 is an older version of the tool, written with the C++ library of the system. It is in
# stage0/, and any C++23 compiler can build it. CXX selects the one to use.
# Stage 1 is the present tool, built by stage 0.
# Stage 2 is the same, built by stage 1. It can differ, because the tool may have learned to build
# programs in another way. This is the result.
# Stage 3, which only `check` needs, is built by stage 2 and must be identical to it.
set -eu
cd "$(dirname "$0")"
mkdir -p build/stage0

CXX=${CXX:-c++}
FLAGS="-std=c++23 -O1 -Wall -Wextra -fno-exceptions -fno-rtti"

# Compile the files of stage 0 all at once, and only if something has changed.
newest=$(ls -t stage0/src/* bootstrap.sh | head -1)
if [ ! -e build/stage0/cxx ] || [ "$newest" -nt build/stage0/cxx ]; then
    echo "Building stage 0 with $CXX"
    pids=
    for file in stage0/src/*.cpp; do
        # shellcheck disable=SC2086
        $CXX $FLAGS -c "$file" -o "build/stage0/$(basename "$file" .cpp).o" &
        pids="$pids $!"
    done
    for pid in $pids; do
        wait "$pid" || exit 1
    done
    $CXX build/stage0/*.o -o build/stage0/cxx
fi

# build_with <program> <result>: build the tool from nothing, so that <program> does all the work.
# The directory has only results of earlier builds.
build_with() {
    rm -rf build/release
    "$1" build --release >build/log || {
        cat build/log
        exit 1
    }
    rm -f "$2"  # macOS does not like it if a program changes that was started before
    cp build/release/cxx "$2"
}

echo "Building stage 1"
build_with build/stage0/cxx build/stage1
echo "Building stage 2"
build_with build/stage1 build/stage2
# Others may use the old one just now, so replace it in one step.
cp build/stage2 build/cxx.new
mv build/cxx.new build/cxx
[ "${1:-}" = check ] || exit 0

echo "Building stage 3"
build_with build/stage2 build/stage3
cmp build/stage2 build/stage3 || {
    echo "stage 3 is not the same as stage 2"
    exit 1
}

# The place of the sources must not matter either.
echo "Building a copy in another directory"
copy=$(mktemp -d)
trap 'rm -rf "${copy:?}"' EXIT
tar -C .. -cf - --exclude build packages extra tool | tar -C "$copy" -xf -
(cd "$copy/tool" && "$OLDPWD/build/stage2" build --release) >build/log 2>&1 || {
    cat build/log
    exit 1
}
cmp build/stage2 "$copy/tool/build/release/cxx" || {
    echo "the program contains something from the directory where it was built"
    exit 1
}
echo "Stage 3 and the copy are the same as stage 2"
