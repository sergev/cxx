# Publishing

Who may publish to the remote repository, how that is checked, and what users can rely on.
[repository.md](repository.md) describes the files themselves.

> **This is a design.** Nothing of it is built yet.

## Overview

The repository is a Git repository on GitHub, `cxxpkgs/cxxpkgs.github.io`, and its files are the web
site. Authors send packages as pull requests. A workflow of GitHub Actions, called the **service**
here, checks them and writes the index. There is no server of our own, and so no passwords, no
tokens and no database that could be stolen.

| Part | Task |
|---|---|
| `cxx publish` | Builds the package, makes the archive, pushes it with `git` to the author's fork |
| The author | Opens the pull request, at the address that `cxx` prints |
| The service | Checks the author and the archive, and adds the version |
| A maintainer | Approves each new name |

## Accounts

An author is an account on GitHub. It is identified by its number, not its login, because a login
can be changed and then taken by somebody else.

`cxx` has no login command and keeps no secrets. `git` pushes with whatever the author has set up
for GitHub.

## Ownership

`owners/<name>.toml` in the repository lists who may publish a package:

```toml
[[owner]]
id = 1234567
login = "somebody"      # for people; only the number counts
```

- The author of the first version becomes the owner.
- Every owner can publish, yank, and add or remove owners. At least one must remain.
- A new owner must agree in the pull request, so that nobody is made responsible for a package
  without knowing.
- The [rules for names](repository.md#names) say what happens to abandoned packages.

## What can be requested

A pull request does exactly one of these things, and is refused if it changes any other file:

| Request | Change |
|---|---|
| Publish a version | Adds `packages/<name>/<version>.zip` |
| Yank a version, or undo that | Changes `yanked` of one version in `index/<name>.toml` |
| Change the owners | Changes `owners/<name>.toml` |

Nobody sends an index entry for a new version. The service makes it from the archive, so that the two
cannot disagree.

## Checks

For every request:

1. The account that opened the pull request is an owner. For a new name, a maintainer has approved
   exactly this commit.
2. The request does one thing from the table above.

For a new version also:

3. The archive follows all [rules](repository.md#archive).
4. Its `cxx.toml` is valid, and has the name and version that the path says. `description` and
   `license` are there.
5. The version is not in the index, yanked or not.
6. The name follows the rules, and does not differ from another one only by underscores.
7. All dependencies come from this repository, and it has versions that they accept.

The service does not compile the package. `cxx publish` has done that, but nobody can rely on it,
because an author can send an archive without `cxx`.

Then the service makes one commit with the archive and the new index, and closes the pull request.
It reads the commit that it checked, so later changes to the request have no effect.

## Rules for the service

The service can write to the repository, and reads files from strangers. Therefore:

- It runs only the workflow and the scripts of the branch `main`, never those of the request.
- It treats everything in a request as data. Names, titles and paths are never put into a shell
  command, and the archive is unpacked only in memory.
- Its token can write to this repository and nothing else, and it has no other secrets.
- Actions of others are named by commit, not by tag.
- Requests are handled one after another.

## Rules for the repository

- Nobody can rewrite or delete `main`, so its history shows who changed what and when.
- Maintainers need two-factor authentication.
- A maintainer changes the scripts of the service by a pull request, and never edits `packages/` or
  `index/` by hand.

## What users can rely on

| Danger | Protection |
|---|---|
| Somebody changes files on the way | TLS |
| A published version is changed later | The checksum in `cxx.lock`. Without a `cxx.lock`, only the history of the repository |
| A stranger publishes a new version of a package | Only owners can |
| A name that looks like a known one | Underscores do not count, and a maintainer looks at new names |
| An archive that writes files to other places | The service and `cxx` both check it |
| A new version that is malicious | The lowest acceptable version is used, so nobody gets a new one without asking |
| Code that runs during a build | There are no build scripts |

And what nothing here protects against:

- **A malicious author.** Nobody reads the code of packages. It runs when the program runs.
- **A stolen account of an owner** can publish new versions, until somebody notices and they are
  yanked. It cannot change old ones.
- **A maintainer, or GitHub itself**, can change everything. Checksums in `cxx.lock` reveal changes of
  versions that are in use. Archives have no signatures of their authors.

## Problems and answers

- **A malicious package:** a maintainer yanks all its versions. If the files themselves do harm, or the
  law demands it, they are removed too. That is the only case, and breaks builds on purpose.
- **A stolen account:** a maintainer removes the owner until the account is safe again.
- **Limits of GitHub:** a site can have about 1 GB, and 100 GB of traffic in a month. That is
  enough to begin with. Any other web server can serve the same files, but users must then change the
  address, or `cxx` its default.
