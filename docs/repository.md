# Repositories

How packages are stored, selected and fetched. The [README](../README.md) explains the
ideas; this file has the details.

## The directory `~/.cxx`

| Path | Contents |
|---|---|
| `config.toml` | Settings. Optional |
| `repo/` | The usual place for a local repository. Used only if `config.toml` names it |
| `packages/<name>/<version>-<hash>/` | Packages taken from a repository |
| `index/<hash>/<name>.toml` | Index files of a remote repository |
| `git/<name>-<hash>/<commit>/` | Packages taken from Git |
| `bin/` | Programs from `cxx install` |
| `install/<name>/` | Where `cxx install` builds. It stays only after an error |
| `lock` | Keeps two `cxx` processes from changing these files at once |

The environment variable `CXX_HOME` replaces `~/.cxx`. Everything except `config.toml`,
`repo/` and `bin/` can be deleted at any time; `cxx` gets it again when it is needed.

Libraries are here only as source. Their compiled files are in the directory `build` of each
project.

`config.toml` has one setting, the absolute path of a local repository, or the address of a
[remote one](#remote-repositories):

```toml
[repository]
default = "/home/me/.cxx/repo"
```

Without it, `cxx` uses `https://cxxpkgs.github.io`. `cxx publish` needs a local repository.

## Layout of a repository

```
index/<name>.toml                 all versions of a package
packages/<name>/<version>/        the files of one version
```

Only `cxx publish` writes there. It builds the package first, and refuses one with a
dependency that is not in the repository. It warns if there is no licence: a file at the top whose
name starts with `LICENSE`, `LICENCE` or `COPYING`.

### Index

```toml
[[version]]
version = "0.1.0"
checksum = "sha256:9f86d081884c7d65..."
yanked = false
dependencies = { core = "0.1", sys = "0.1" }
linux-dependencies = { epoll = "0.1" }
```

| Key | Contents |
|---|---|
| `version` | Three numbers. Each version appears once |
| `checksum` | See below |
| `yanked` | If true, only projects that have the version in `cxx.lock` can use it |
| `dependencies` | Name and requirement of each package in `[dependencies]` |
| `macos-dependencies`, `linux-dependencies` | The same for `[target.<system>.dependencies]`. Left out if empty |

The index does not contain `[dev-dependencies]`, since only the tests of the package itself
need them. Unknown keys are an error: they may change the meaning of an entry.

### Files of a package

A published package contains all files of its directory except:

- files and directories whose names start with a dot
- `build/` and `cxx.lock` at the top

Symbolic links are not allowed, because they might lead out of the package. File names must
not contain control characters or backslashes.

### Checksum

1. Take the SHA-256 of the contents of each file, as 64 lowercase hexadecimal digits.
2. Write one line for each file: the digits, two spaces, the path relative to the package
   with `/` between the parts, and a line feed. Sort the lines by path, comparing bytes.
3. The checksum is `sha256:` and the SHA-256 of these lines.

The lines have the format of `sha256sum`. Permissions and times do not count.

## Remote repositories

A remote repository is a set of files on a web server. `cxx` only downloads from it. It is selected
by its address:

```toml
[repository]
default = "https://packages.example.com"
```

The address may contain a port and a path, but no user name, password, `?` or `#`. A `/` at the end
makes no difference. It must start with `https://`. Only for `localhost`, `127.0.0.1` and `[::1]`
can it be `http://`, which is meant for tests.

### Layout on the server

| Address | Contents |
|---|---|
| `<address>/index/<name>.toml` | The same file as in a local repository |
| `<address>/packages/<name>/<version>.zip` | The files of one version |

- The server answers 404 or 410 for a package that does not exist. Every other status except 200
  is an error, so that a broken server does not look like a missing package.
- It may redirect, up to 5 times, but not from `https://` to `http://`.
- An archive never changes, so it can be cached forever. An index changes when a version is
  published or yanked, and should be cached for a few minutes at most.
- When a version is added, its archive must be there before the index mentions it.
- There is no number for the version of this format. An incompatible one gets another address.

### Archive

A zip file. The archive of `io` 0.1.0 contains one directory `io-0.1.0/`, and in it the
[files of the package](#files-of-a-package).

A zip file lists its contents twice: in a header before each file, and in the central directory at
the end. Programs that believe different lists see different files. So `cxx` accepts only a simple
form, in which both must agree and nothing can hide:

- The file starts with the first entry. Each entry begins where the one before it ends, in the
  order of the central directory, which follows the last entry. Then comes the end record, without
  a comment, and nothing after it.
- Both headers of an entry have the same name, flags, method, CRC-32 and sizes.
- The method is 0 (stored) or 8 (deflate).
- There is no encryption, no zip64, no division into several files, no extra fields, and no sizes
  after the data (flag bit 3).
- Entries are ordinary files and directories. The name of a directory ends with `/`, and it has no
  contents. If the attributes contain a Unix file type, it must be the same. Links are errors.
- The data of each file has exactly the size and the CRC-32 in the headers, and uses all of its
  compressed bytes.

The names have rules too:

- They are UTF-8, whether or not flag bit 11 says so.
- Each one starts with `<name>-<version>/`. It has no empty part, `.` or `..`, and is not absolute.
- The rest is a path that could be published: no hidden names, no `build/` or `cxx.lock` at the
  top, no control characters or backslashes.
- No file appears twice, and none has the name of a directory.

The archive has at most 32 MiB, and its files together at most 256 MiB. `cxx` stops when the data of
a file is longer than its header says, so a small archive cannot fill the memory or the disk.

Owners, permissions and times are ignored. Directories need no entries of their own.

`zip -X -r` and the module `zipfile` of Python create such archives. The `tar` of macOS does not,
because it writes the sizes after the data.

### Setting up a server

`tool/make-site.py <repository> <directory>` turns a local repository into the files for a server.
It checks the checksums, and makes the same archive from the same package every time. Run it again
after publishing more packages: it adds the new archives first and then replaces the indexes, so the
directory can be one that the server is using.

`tool/make-manuals.py <directory>` then makes the pages for people: `index.html`, and `manual/` with the
manual of each package. They show the newest version that is not yanked. `cxx` does not use them.
HTML in a manual is shown as text, and links can only lead to other manuals and to `https://`.

Any web server will do. It needs no special settings, except that missing files must give the status
404. Copy new archives to the server before the indexes.

The library is at <https://cxxpkgs.github.io>, which GitHub Pages serves from the repository
[cxxpkgs.github.io](https://github.com/cxxpkgs/cxxpkgs.github.io). To add packages,
follow the steps in [Releases](#releases). All files of a commit
appear at once, though copies in caches can be 10 minutes old. The file `.nojekyll` must
stay, so that GitHub serves the files as they are.

### Downloading

`cxx` does this itself, with the packages `http` and `tls`, and needs no other program. It also unpacks
the archives itself, so no entry can be written to a wrong place, whatever the archive says.

- The server needs TLS 1.3 or 1.2, and a certificate from an authority that the system trusts. There
  is no option to turn this off. The variable `SSL_CERT_FILE` or `CURL_CA_BUNDLE` can name a file with
  other authorities, in the form PEM. This is also necessary on macOS for those that were added to
  the keychain, such as the one of a company.
- The variables `https_proxy`, `http_proxy`, `all_proxy` and `no_proxy` work as with `curl`, but only
  for proxies with an address that starts with `http://`.
- It gives up if there is no connection after 10 seconds, or if less than 1 KB/s arrives for 30
  seconds. After problems that may be temporary, such as the status 503, `cxx` tries
  2 more times, with pauses of 1 and 2 seconds.
- Up to 8 files are downloaded at once.
- An index has at most 8 MiB.

A package is fetched like this:

1. Download the archive to a temporary file in `~/.cxx/packages/<name>/`.
2. Check the rules for the headers and names above. Only then unpack it into a temporary directory
   next to it.
3. Compare the [checksum](#checksum) of the files with the one in the index.
4. Give the directory its final name, and delete the archive.

`cxx` prints a line such as `Downloading io 0.1.0` to standard error for each one.

After an error both are deleted. What is left of an interrupted attempt is never used, and the next
one removes it.

The checksum does not protect against the owner of the server, who also writes the index. It
finds damage, and together with `cxx.lock` it makes sure that a version stays what it was when it
was first used.

### Caching

Packages are cached without limit, because they never change. Their directories have the checksum in
the name, so it does not matter which repository they came from.

Index files are kept in `index/<hash>/<name>.toml`, where the hash is the first 16 digits of the
SHA-256 of the address without a `/` at the end. They can change, so there are two cases:

| Case | Index |
|---|---|
| The version comes from `cxx.lock`, and the cached index has it with the same checksum | The cached one; the server is not asked |
| Everything else: no `cxx.lock`, a changed requirement, or a version that is not in the cache | Downloaded again, but only once in each run of `cxx` |

- So a project with a `cxx.lock` needs the network only for packages that are not in the cache. If
  all are there, it can be built without a network.
- An old index does little harm. The lowest acceptable version is used, so new versions change
  nothing. It can only lack a version that is needed, or not know that one was yanked.
- An index replaces the cached one only after it was read without errors.
- "Not found" is not cached.

### Errors

If an index cannot be downloaded because the server cannot be reached or has a problem (a status of
500 or more, or 429), `cxx` uses the cached one and prints a warning. It does not ask this server
again in the same run, so that one without a network is not slow. Without a cached index, this
is an error.

Everything else stops the build, above all a wrong certificate. As always, the first line says what failed, and the note what to
do or what exactly went wrong:

| Problem | Message | Note |
|---|---|---|
| No list of authorities | `cannot make a secure connection to '<address>'` | the reason |
| No connection, or it was lost | `cannot download '<url>'` | the reason |
| The certificate is not good | `cannot download '<url>'` | `no secure connection to '<host>': the certificate has expired` |
| A status other than 200, 404 or 410 | `cannot download '<url>'` | `the server answered with status 403` |
| No index (404) | `package 'io', needed by 'app', is not in the repository` | the address |
| No archive (404) | `the files of 'io' 0.1.0 are missing in the repository` | the URL |
| The index is not valid | the usual messages for an index, with the URL as the file | |
| The archive is damaged or too large, or its structure is not as above | `the archive of 'io' 0.1.0 cannot be unpacked` | the reason |
| A file in the archive breaks a rule | `the archive of 'io' 0.1.0 is not allowed to contain '<path>'` | the rule |
| Wrong checksum | `the files of 'io' 0.1.0 do not match the checksum in the index` | |
| Different from `cxx.lock` | `'io' 0.1.0 in the repository is not the same as in cxx.lock` | as for a local one |

Paths from an archive are shown with control characters replaced, since they can contain anything.

`cxx publish` cannot add to a remote repository yet, and says so before it builds anything.

## Names

Names are flat: there is one `json`, and no `somebody/json`. The name of a package is also the name
of its module and namespace, so two packages with the same name could not be in one program anyway.

- Who publishes a name first owns it. The names of the library belong to its authors.
- A name may not differ from another one only by underscores, such as `filesystem` and
  `file_system`. That would invite mistakes, and packages that live on them.
- A name is never freed, even if all its versions are yanked. Otherwise an update could bring the
  code of a stranger.
- This is also true for abandoned packages. Only the owner can give a name to somebody else. Who
  wants to continue the work without the owner publishes it with another name.

Flat names can be extended later: a name with an owner would need a character that names cannot
contain now.

## Choosing versions

A requirement has one to three numbers; missing ones are 0. It accepts a version that is not
lower and is **compatible**: the first number is the same and, if that is 0, the second too.

| Requirement | Accepts |
|---|---|
| `"1.2"` | 1.2.0 and later, before 2.0.0 |
| `"0.1.3"` | 0.1.3 and later, before 0.2.0 |
| `"0.1"` | 0.1.0 and later, before 0.2.0 |

`cxx` selects versions like this:

1. For each requirement, take the lowest version in the index that it accepts and that is not
   yanked. Usually this is just the version that the requirement names.
2. Do the same for the dependencies of every version found this way.
3. Use the highest version found for each package.
4. Stop if two selected packages need incompatible versions of a third one.

Dependencies for all systems and the `[dev-dependencies]` of the main package take part, so
that `cxx.lock` is the same everywhere. Only the packages that a build needs are fetched.

So a new version in the repository changes nothing by itself. `cxx update` raises the requirements
in `cxx.toml` to the newest compatible versions that are not yanked, and then selects again. It does
not change what the dependencies ask for: to get a newer version of a package that only they use,
add it with `cxx add`.

A package from a local directory, from Git or from a workspace takes the place of every
version in the repository. It must have a version that the others accept.

## `cxx.lock`

```toml
# Generated by cxx. Do not edit it, but commit it to version control.
format = 1
requirements = ["io 0.1.0", "test 0.1.0"]

[[package]]
name = "color"
version = "0.3.0"
git = "https://example.com/color.git"
tag = "v0.3.0"
commit = "2f1c..."

[[package]]
name = "core"
version = "0.1.0"
checksum = "sha256:..."
```

- `requirements` lists what the manifests of the local packages ask for. As long as it is the
  same, the locked versions are used.
- When it changes, versions are selected again as described above. A yanked version remains
  acceptable if it was locked before.
- A checksum that differs from the one in the index is an error: published versions never
  change.
- For Git, the commit counts, not the tag. So a moved tag does not change a build.
- There is no file if no package comes from a repository or from Git.

## Workspaces

To work on several packages at once, put a file `workspace.toml` in a directory above
them:

```toml
directories = ["."]
```

Every subdirectory of the listed directories that has a `cxx.toml` is a **member**. When a
build needs a package with the name of a member, it uses that directory and not the
repository. The manifests keep their ordinary version requirements. `cxx` uses the first such
file in the directory of the main package or above it.

The paths are relative to the file, or absolute. So a project elsewhere can use unpublished
library packages by listing their directory.

While a build uses a member, `cxx.lock` is not changed.

The library files of a member are compiled into its own directory `build`, once for all projects
that use it. [tool.md](tool.md#shared-results) has the details.

## Versions of the library

A published version never changes, and each package has its own versions:

- **A package gets a new version when any of its published files has changed**, also tests, comments and
  the manual, because the checksum covers all. Other packages keep theirs.
- **The first change after a release raises the version.** Later ones only raise it again if they are
  incompatible and the first was not.
- **A change that can break a program raises the second number**, from 0.1.3 to 0.2.0: something is
  removed, renamed, or does something else. Everything else raises the third one, also additions. Any
  package can make an incompatible change at any time.
- **A requirement for an incompatible version is an incompatible change too.** A build contains only one
  version of each package. So if `io` 0.1.3 needed `core` 0.1, and now needs `core` 0.2, it becomes
  0.2.0: otherwise it would break programs that use `core` 0.1. For a package such as `core` this goes on
  through nearly the whole library, so collect such changes.
- **At a release, a package requires the present versions of the library packages that it uses.** The
  lowest acceptable version is the one that users get, and it must have everything that the package
  calls. Tests in the workspace do not notice if it does not, because they use the newest code.
- The tool `cxx` is not in the repository, and its version has nothing to do with those of the library.

`tool/release.py check` compares all packages with the published ones, and finds those that need a
higher version by the first or the fourth rule. Whether a change can break a program is for people to
decide.

Each release gets a Git tag such as `io-0.1.0`, or `cxx-0.1.0` for the tool. `packages/` has only the
newest version of each package.

Between releases, a package can change several times under the same new version. So after an update
of this repository, `packages/publish.sh` can find other files with that version in the local
repository, and refuse to replace them. Then delete that repository and publish again, unless it
also contains packages of your own.

### Releases

`tool/release.py` releases all packages in `packages/` whose version is not published yet:

1. `tool/release.py prepare` raises their requirements, and checks the versions. Commit and push the
   result, and wait until CI has passed.
2. `tool/release.py site <clone>` adds the new versions to a clone of the website. It takes only what
   is committed, builds every new package with the published versions of the others and not with the
   workspace, and stops at any warning. It also makes the pages with the manuals. If anything is
   wrong, it does not change the clone.
3. Look at the changes in the clone, then commit and push them there. **From this moment on, these
   versions can never change.**
4. `tool/release.py tag` compares the packages with the website and sets the tags. This must be the
   same commit as in step 2. Then run `git push --tags`.
