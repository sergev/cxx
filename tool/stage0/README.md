# Bootstrap stage 0

An older version of the `cxx` tool that uses the C++ library of the system. Its only purpose is to
build the present tool on a machine that has no `cxx` yet. `tool/bootstrap.sh` takes care of it.

Do not add features here. What counts is that `cxx build --release` works in `tool/`. So the
packages in `tool/`, `packages/` and `extra/` may use only what this version knows:

- the manifest keys that existed when this version was frozen: version requirements, `[features]`,
  `[target.<system>.dependencies]` and `[profile.*]`
- workspaces
- files for one system, such as `file.macos.cpp`

If the tool or the library needs something else from the build, such as a new compiler flag, teach
it to this version first. The new tool may build programs in another way: stage 2 is then different
from stage 1, and only stage 2 counts.

It was tested well when it was the tool itself. Now only the bootstrap tests it.
