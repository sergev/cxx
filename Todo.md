# Todo

The plan for `cxx`, its library and its repository; the [README](README.md) describes the design.

The tool builds itself, the library has 25 packages, and `cxx` downloads them from
<https://cxxpkgs.github.io>. So far all packages have one author. The first release is
out, and [docs/start.md](docs/start.md) shows how to begin. The next steps are
therefore: a safer and faster library, and then a wider one. Packages by others come last.

- Do the stages in order, and the tasks of a stage too, unless a task says otherwise.
- Delete a task when it is done, in the same commit. What is worth knowing goes into `docs/`.
- A stage is finished when its **Done when** is true on macOS and Linux.

## Stage D: A safer and faster library

These tasks do not depend on each other. D1 and D2 matter most, because `cxx` itself reads data
from the network with this code.

- [ ] **D0** Complete `json` and `toml`: `json` needs writing, and `toml` the rest of the language.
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

Start with what [docs/findings.md](docs/findings.md) and the first users miss most.

- [ ] **E1** `http`: other methods than GET, own headers, and compressed answers.
- [ ] **E2** `time`: the local time, and the rules for summer time.
- [ ] **E3** A package for command-line options, with help text.
- [ ] **E4** A package for regular expressions, whose time grows only linearly with the text.
- [ ] **E5** `thread` and `sync`: a pool of threads, channels, and read-write locks.
- [ ] **E6** Signals and the size of the terminal, for interactive programs.
- [ ] **E7** An HTTP server, and then the server side of TLS, which needs signing in `crypto`.

**Done when** the three programs in `docs/findings.md` use these packages instead of their own code.

## Open questions

Each needs a short written answer before any code. None of them blocks a stage.

- **C libraries.** How does a package wrap one, without headers and build scripts? Many users will
  ask for this first.
- **Asynchronous I/O.** Own packages with coroutines, or part of `io` and `net`? Decide before E7.
- **Windows.** What must change in `sys`? Its interface has no system types, so the rest should
  carry over.
- **GCC.** It needs a second module format, other flags and other built-ins. Is it worth that?

## Stage F: Packages by others

[docs/publishing.md](docs/publishing.md) has a design: pull requests on GitHub, checked by GitHub
Actions.

- [ ] **F1** Decide whether to build that design, or a server of our own with accounts and tokens.
      The tasks below are for the first.
- [ ] **F2** Write the program that checks a request and makes the index entry. Use the code of
      `cxx` for archives, manifests and names, so that both always have the same rules.
- [ ] **F3** Test it with requests that break each rule in the design.
- [ ] **F4** Add the workflow to a private copy of the repository and try it there, with a second
      account as the stranger.
- [ ] **F5** Protect `main` in the public repository, require two-factor authentication, add the
      owners of the library packages, and turn the workflow on.
- [ ] **F6** `cxx publish` for the remote repository: make the archive, push it to the fork of the
      author, and print the address that opens the request.
- [ ] **F7** `cxx yank <name> <version>`, and `--undo`.
- [ ] **F8** `cxx search <words>`, and a list of all packages on the web site. Both need one file
      with names and descriptions, made by the service.

**Done when** a second author has published a package, and a new version of it, without help from a
maintainer except the approval of the name.
