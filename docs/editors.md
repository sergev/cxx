# Editors

Every build writes `build/compile_commands.json`. With it, `clangd` can show errors while you type,
go to definitions, also in other packages, and complete names. Most editors can use `clangd`. This
is not in `cxx` 0.1.0 yet, so build the tool from its sources.

- **Run `cxx check` first.** It knows all files, also tests and examples. Then open the directory
  with `cxx.toml`.
- **Run it again after changing a module**, or build, so that other files see the change. If that
  fails, they keep the last good version of the module.
- **`clangd` must be from the same LLVM as the compiler.** Apple's does not work.

| System | `clangd` |
|---|---|
| macOS | `/opt/homebrew/opt/llvm/bin/clangd` |
| Debian and Ubuntu | `clangd-23`. `llvm.sh` installs it with the compiler |

## Visual Studio Code

Install the extension `clangd` by LLVM. Then write this to `.vscode/settings.json`, with the right
path for your system:

```json
{
    "clangd.path": "/opt/homebrew/opt/llvm/bin/clangd",
    "clangd.arguments": [
        "--compile-commands-dir=${workspaceFolder}/build",
        "--experimental-modules-support"
    ]
}
```

Use the same arguments in other editors:

- `--compile-commands-dir` is for the source files of packages in `~/.cxx`, which you see when you
  go to a definition there. Leave it out if several packages are open at the same time: then each
  file uses the `build/` of its own package.
- `--experimental-modules-support` also completes names after `io::`, and sees changes in modules
  when they are saved, without a build. It needs the option above. LLVM calls it experimental, so if
  something is strange, try without it.