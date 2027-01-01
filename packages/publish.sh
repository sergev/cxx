#!/bin/bash
# Publish all library packages to the local repository. Needed once after a fresh clone, so that
# other projects can use them, and again after the version of a package has changed.
#
# CXX_TOOL selects the cxx program, and CXX_HOME the place of the repository.
set -eu
cd "$(dirname "$0")"
cxx=${CXX_TOOL:-$PWD/../tool/build/cxx}

# Each package comes after those it depends on.
for name in core math sys crypto algo alloc collections zlib text env fmt time sync thread io fs process net random x509 tls http test; do
    (cd "$name" && "$cxx" publish)
done
