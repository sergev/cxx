#!/bin/bash
# Publish all library packages to a local repository, so that other projects can use them as they are
# here, and not as they are on the web. Needed again after the version of a package has changed.
#
# The repository is the one in ~/.cxx/config.toml, which must be a directory. CXX_TOOL selects the cxx
# program, and CXX_HOME replaces ~/.cxx.
set -eu
cd "$(dirname "$0")"
cxx=${CXX_TOOL:-$PWD/../tool/build/cxx}

# Each package comes after those it depends on.
for name in core math sys crypto algo alloc collections zlib text env fmt json time toml sync regex thread io cli fs process net random x509 tls http test; do
    (cd "$name" && "$cxx" publish)
done
