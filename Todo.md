# Todo

Work plan for the design in [README.md](README.md). Do the tasks in order: each one
relies only on those before it. A stage is finished when its **Done when** check passes
on both macOS and Linux.

The stages match the README roadmap. Finished ones are removed from this file:

| Stage | Result | Described in |
|---|---|---|
| 0 | Tests of the toolchain | [docs/toolchain.md](docs/toolchain.md) |
| 1 | The bootstrap tool | [docs/tool.md](docs/tool.md) |
| 2 | The first library packages | [docs/style.md](docs/style.md) |
| 3 | The local repository | [docs/repository.md](docs/repository.md) |
| 4 | The rest of the library | `packages/*/src/lib.cppm` |
| 5 | The tool builds itself | [docs/tool.md](docs/tool.md) |

These are not the *bootstrap* stages 1 and 2 of the `cxx` tool, which are always called
"bootstrap stage N" here.

## Decisions to make

Each has a suggested answer. The stage shows when it is needed.

| Stage | Question | Suggestion |
|---|---|---|
| 6 | How does the self-hosted tool use HTTPS without a TLS package? | Run the system's `curl`; replace it later |

## Stage 6: Remote repository

### Downloading

- [x] **6.1** Extend `docs/repository.md` with the remote layout, archive format, caching
      and error handling.
- [ ] **6.2** Accept an `https://` address in `config.toml`. Download and cache index files.
- [x] **6.3** Add package `zlib` to `packages/`: decompress, with a limit for the size, and CRC-32.
      Test it with damaged data too.
- [ ] **6.4** Download and unpack zip archives, then verify checksums. Reject entries that
      would be written outside the package directory.
- [ ] **6.5** Build without a network when everything needed is already cached.
- [ ] **6.6** Write a script that turns a local repository into a static site, and put it on a web
      server.
- [ ] **6.7** Test failures: lost connection, damaged archive, missing version.

### Publishing

- [ ] **6.8** Decide the package name policy, which is an open question in the README.
- [ ] **6.9** Design accounts, tokens and package ownership. Write down the security model.
- [ ] **6.10** Build the service: check identity, validate the package, store the archive,
      update the index.
- [ ] **6.11** Extend the publishing command to the remote service, and add yanking.
- [ ] **6.12** Publish the standard library and make the remote repository the default.

**Done when** a new machine with only Clang, Ninja and `cxx` can build the README example
from the remote repository, and a second author can publish a package.

## Later

Parts of the library that were left out on purpose:

- [ ] Time zones: the local time, and the rules for summer time
- [ ] Detached threads, read-write locks and channels

Open questions from the README that no stage above depends on:

- [ ] GCC support
- [ ] Asynchronous I/O
- [ ] Wrapping C libraries
- [ ] Windows. The interface of `sys` has no system types, so it should carry over.
