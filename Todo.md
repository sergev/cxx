# Todo

The plan for `cxx`, its library and its repository; the [README](README.md) describes the design.

The tool builds itself, the library has 23 packages, and `cxx` downloads them from
<https://cxxpkgs.github.io>. So far all packages have one author. The plan is therefore: first a
release that others can try, then what they need every day, then packages by others.

- Do the stages in order, and the tasks of a stage too, unless a task says otherwise.
- Delete a task when it is done, in the same commit. What is worth knowing goes into `docs/`.
- A stage is finished when its **Done when** is true on macOS and Linux.

## Stage A: First release

After this, published versions never change. So everything that is hard to change comes first.

- [ ] **A1** Write three programs of a few hundred lines with the library from the web, each in its
      own directory outside this repository: for example a `grep`, a downloader, and a server that
      answers over TCP. Write down what is missing or awkward.
- [ ] **A2** Review the exported names of all packages with that list, and with
      [docs/style.md](docs/style.md). Change now what would break users later.
- [ ] **A3** Add a `LICENSE` to the 19 library packages without one, and to `json` and `toml`,
      because an archive is all that a user gets. Let `cxx publish` warn if there is none.
- [ ] **A4** Decide how versions work after 0.1.0: when a package gets a new one, whether all get it
      together, and who checks that a changed package has a new one. Ideally CI does.
- [ ] **A5** Publish the library to `cxxpkgs.github.io` for good, set the Git tags, and remove the
      word "trial" there and in the documents.
- [ ] **A6** Make `https://cxxpkgs.github.io` the default of `cxx`. A local repository remains
      possible with `config.toml`; decide what `cxx publish` does without one.
- [ ] **A7** Let CI make programs `cxx` for macOS and for Linux on x86-64 and arm64, and attach them
      to a release on GitHub, with checksums. Nobody should need to build the tool to try it.
- [ ] **A8** Write `docs/start.md`: from an empty machine to a program with a dependency and a test.
      Let CI follow it on all systems, with the released `cxx` and the repository on the web.

**Done when** somebody who has only Clang and Ninja can follow `docs/start.md` without help.

## Stage B: Daily work

- [ ] **B1** Write `compile_commands.json`, so that `clangd` and editors understand a project. Find
      out first how well `clangd` 23 handles modules.
- [ ] **B2** `cxx add <name>` and `cxx remove <name>`: change `cxx.toml` and keep its comments.
- [ ] **B3** `cxx update`: raise requirements to the newest compatible versions. Today the only way
      is to edit `cxx.toml`, because the lowest acceptable version is used.
- [ ] **B4** `cxx tree`: which packages are used, in which version, and why.
- [ ] **B5** `cxx check`, which finds errors without making a program, and `cxx clean`.
- [ ] **B6** `cxx install <name>`: build a program from the repository and put it into `~/.cxx/bin`.
- [ ] **B7** Builds with the sanitizers of Clang, as far as they work without libc. Otherwise write
      down what does not, and why.
- [ ] **B8** `cxx doc`: make pages from the exported declarations and the comments above them. Put
      those of the library on the web site.

**Done when** the tool itself is developed with an editor that completes names and shows errors, and
no ordinary change of dependencies needs an editor.

## Stage C: Packages by others

[docs/publishing.md](docs/publishing.md) has a design: pull requests on GitHub, checked by GitHub
Actions.

- [ ] **C1** Decide whether to build that design, or a server of our own with accounts and tokens.
      The tasks below are for the first.
- [ ] **C2** Write the program that checks a request and makes the index entry. Use the code of
      `cxx` for archives, manifests and names, so that both always have the same rules.
- [ ] **C3** Test it with requests that break each rule in the design.
- [ ] **C4** Add the workflow to a private copy of the repository and try it there, with a second
      account as the stranger.
- [ ] **C5** Protect `main` in the public repository, require two-factor authentication, add the
      owners of the library packages, and turn the workflow on.
- [ ] **C6** `cxx publish` for the remote repository: make the archive, push it to the fork of the
      author, and print the address that opens the request.
- [ ] **C7** `cxx yank <name> <version>`, and `--undo`.
- [ ] **C8** `cxx search <words>`, and a list of all packages on the web site. Both need one file
      with names and descriptions, made by the service.
- [ ] **C9** Publish `json` and `toml` as the first packages outside the library. `json` needs
      writing, and `toml` the rest of the language.

**Done when** a second author has published a package, and a new version of it, without help from a
maintainer except the approval of the name.

## Stage D: A safer and faster library

These tasks do not depend on each other. The first two matter most, because `cxx` itself reads data
from the network with this code.

- [ ] **D1** Feed random and damaged input to everything that reads data from outside: `zlib`,
      `x509`, `tls`, `http`, `toml`, `json`, and the archives in the tool. Keep what fails as tests.
- [ ] **D2** Find somebody who knows cryptography to review `crypto`, `x509` and `tls`.
- [ ] **D3** Measure: `Map`, `sort`, `fmt`, `String`, `zlib`, reading files, and a build of 200
      files. Compare with libc++ and zlib, and improve what is much slower.
- [ ] **D4** Use the instructions for AES and SHA that most processors have.
- [ ] **D5** Key exchange that is safe from quantum computers (X25519MLKEM768).
- [ ] **D6** Let tests of `sys` use their own temporary files. Now `packages/test.sh` fails if it
      runs at the same time as `packages/test.sh --release`.

**Done when** each reader has survived an hour of random input, and the measurements are in `docs/`.

## Stage E: A wider library

Take what the programs of A1 and the first users miss most; this is only a guess.

- [ ] **E1** `http`: other methods than GET, own headers, and compressed answers.
- [ ] **E2** `time`: the local time, and the rules for summer time.
- [ ] **E3** A package for command-line options, with help text.
- [ ] **E4** A package for regular expressions, whose time grows only linearly with the text.
- [ ] **E5** `thread` and `sync`: a pool of threads, channels, and read-write locks.
- [ ] **E6** Signals and the size of the terminal, for interactive programs.
- [ ] **E7** An HTTP server, and then the server side of TLS, which needs signing in `crypto`.

**Done when** the programs of A1 use these packages instead of their own code.

## Open questions

Each needs a short written answer before any code. None of them blocks a stage.

- **C libraries.** How does a package wrap one, without headers and build scripts? Many users will
  ask for this first.
- **Asynchronous I/O.** Own packages with coroutines, or part of `io` and `net`? Decide before E7.
- **Windows.** What must change in `sys`? Its interface has no system types, so the rest should
  carry over.
- **GCC.** It needs a second module format, other flags and other built-ins. Is it worth that?
