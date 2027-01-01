#!/usr/bin/env python3
"""Find packages that need a higher version before they can be published.

    tool/check-versions.py [<repository> [<package directory>...]]

The repository is a directory or an address, normally https://cxxpkgs.github.io. Without directories,
checks all packages in packages/ and extra/. The rules are in docs/repository.md, "Versions of the
library". Changes nothing. Needs Python 3.11.
"""

import hashlib
import pathlib
import sys
import tomllib
import urllib.error
import urllib.request

LISTS = ("dependencies", "macos-dependencies", "linux-dependencies")


def numbers(version):
    """(0, 1, 0) for "0.1"."""
    parts = [int(part) for part in version.split(".")]
    return tuple(parts + [0] * (3 - len(parts)))


def line(version):
    """Versions are compatible if this is the same."""
    major, minor, _ = numbers(version)
    return (major, minor if major == 0 else 0)


def read_index(repository, name):
    """All published versions of a package."""
    if "://" not in repository:
        file = pathlib.Path(repository, "index", f"{name}.toml")
        text = file.read_text() if file.exists() else ""
    else:
        request = urllib.request.Request(f"{repository.rstrip('/')}/index/{name}.toml",
                                         headers={"User-Agent": "cxx-check-versions"})
        try:
            with urllib.request.urlopen(request, timeout=30) as answer:
                text = answer.read().decode()
        except urllib.error.HTTPError as error:
            if error.code != 404:
                raise
            text = ""
    return tomllib.loads(text).get("version", [])


def checksum(directory):
    """The same as `cxx publish` calculates."""
    files = []
    for path in directory.rglob("*"):
        parts = path.relative_to(directory).parts
        if any(part.startswith(".") for part in parts) or parts[0] in ("build", "cxx.lock"):
            continue
        if path.is_file():
            files.append(("/".join(parts), path))
    lines = hashlib.sha256()
    for name, path in sorted(files, key=lambda file: file[0].encode()):
        lines.update(f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {name}\n".encode())
    return f"sha256:{lines.hexdigest()}"


def requirements(manifest):
    """What a manifest needs, in the form of an index entry."""
    lists = [manifest.get("dependencies", {})]
    lists += [target.get("dependencies", {}) for target in manifest.get("target", {}).values()]
    return {name: value if isinstance(value, str) else value.get("version", "0")
            for members in lists for name, value in members.items()}


def problem_of(directory, repository):
    """What is wrong with the version of a package, or None."""
    manifest = tomllib.loads((directory / "cxx.toml").read_text())
    name, version = manifest["package"]["name"], manifest["package"]["version"]
    published = read_index(repository, name)
    for entry in published:
        if entry["version"] == version:
            if entry["checksum"] == checksum(directory):
                return None
            return f"{name} has changed since {version} was published, and needs a new version"

    # The new version must work wherever the one before it did.
    before = [entry for entry in published
              if line(entry["version"]) == line(version) and numbers(entry["version"]) < numbers(version)]
    if not before:
        return None
    last = max(before, key=lambda entry: numbers(entry["version"]))
    old = {key: value for group in LISTS for key, value in last.get(group, {}).items()}
    for dependency, requirement in requirements(manifest).items():
        if dependency in old and line(old[dependency]) != line(requirement):
            return (f"{name} {version} needs '{dependency}' {requirement}, which is incompatible with "
                    f"{old[dependency]} in {last['version']}, so {name} needs an incompatible version too")
    return None


def main():
    repository = sys.argv[1] if len(sys.argv) > 1 else "https://cxxpkgs.github.io"
    if "://" not in repository and not pathlib.Path(repository).is_dir():
        sys.exit(f"error: there is no directory '{repository}'")
    directories = [pathlib.Path(argument) for argument in sys.argv[2:]]
    if not directories:
        root = pathlib.Path(__file__).resolve().parent.parent
        directories = sorted(file.parent for group in ("packages", "extra")
                             for file in (root / group).glob("*/cxx.toml"))
    problems = [problem for directory in directories if (problem := problem_of(directory, repository))]
    for problem in problems:
        print(f"error: {problem}", file=sys.stderr)
    print(f"{len(directories)} packages, {len(problems)} need another version")
    sys.exit(1 if problems else 0)


main()
