#!/usr/bin/env python3
"""Release packages of the library.

    tool/release.py check [<repository>]     find packages that need a higher version
    tool/release.py prepare [<repository>]   raise the requirements of packages with a new version
    tool/release.py site <clone>             add the new versions to a clone of the website
    tool/release.py tag [<repository>]       set a Git tag for each new version that is published

The repository is the directory or address of a website with packages, normally
https://cxxpkgs.github.io. docs/repository.md explains the steps, under "Releases", and the rules for
versions. Nothing here commits or pushes. CXX_TOOL selects the cxx program. Needs Python 3.11.
"""

import concurrent.futures
import hashlib
import io
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import tomllib
import urllib.error
import urllib.request
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
WEBSITE = "https://cxxpkgs.github.io"
LISTS = ("dependencies", "macos-dependencies", "linux-dependencies")


def fail(message):
    sys.exit(f"error: {message}")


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
                                         headers={"User-Agent": "cxx-release"})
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


class Package:
    def __init__(self, directory):
        self.directory = directory
        manifest = tomllib.loads((directory / "cxx.toml").read_text())
        self.name, self.version = manifest["package"]["name"], manifest["package"]["version"]
        self.requirements = requirements(manifest)


def read_packages(root):
    """The packages of the library below a directory, by name."""
    packages = [Package(file.parent) for file in sorted((root / "packages").glob("*/cxx.toml"))]
    return {package.name: package for package in packages}


def read_indexes(repository, packages):
    return {name: read_index(repository, name) for name in packages}


def new_packages(packages, indexes):
    """Those whose version is not published yet."""
    return [package for package in packages.values()
            if all(entry["version"] != package.version for entry in indexes[package.name])]


def problem_of(package, published):
    """What is wrong with the version of a package, or None."""
    name, version = package.name, package.version
    for entry in published:
        if entry["version"] == version:
            if entry["checksum"] == checksum(package.directory):
                return None
            return f"{name} has changed since {version} was published, and needs a new version"

    # The new version must work wherever the one before it did.
    before = [entry for entry in published
              if line(entry["version"]) == line(version) and numbers(entry["version"]) < numbers(version)]
    if not before:
        return None
    last = max(before, key=lambda entry: numbers(entry["version"]))
    old = {key: value for group in LISTS for key, value in last.get(group, {}).items()}
    for dependency, requirement in package.requirements.items():
        if dependency in old and line(old[dependency]) != line(requirement):
            return (f"{name} {version} needs '{dependency}' {requirement}, which is incompatible with "
                    f"{old[dependency]} in {last['version']}, so {name} needs an incompatible version too")
    return None


def check(packages, indexes):
    """Ends the program if a version is wrong."""
    problems = [problem for package in packages.values()
                if (problem := problem_of(package, indexes[package.name]))]
    for problem in problems:
        print(f"error: {problem}", file=sys.stderr)
    if problems:
        fail(f"{len(problems)} of {len(packages)} packages need another version")


def low_requirements(package, packages):
    """Dependencies that the package was tested with in a newer version than it asks for."""
    return [name for name, requirement in package.requirements.items()
            if name in packages and numbers(requirement) != numbers(packages[name].version)]


def raise_requirements(package, packages):
    """Changes only the numbers in cxx.toml, in the sections with dependencies but not for tests."""
    file = package.directory / "cxx.toml"
    low = low_requirements(package, packages)
    result, is_inside = [], False
    for text in file.read_text().splitlines(keepends=True):
        if text.startswith("["):
            is_inside = re.match(r"\[(target\.\w+\.)?dependencies\]", text) is not None
        name = re.match(r"[\w-]+", text)
        if is_inside and name and name[0] in low:
            text = re.sub(r'(=\s*"|version\s*=\s*")[0-9.]+"',
                          lambda match: f'{match[1]}{packages[name[0]].version}"', text, count=1)
        result.append(text)
    file.write_text("".join(result))
    if left := low_requirements(Package(package.directory), packages):
        fail(f"cannot change the requirement for '{left[0]}' in '{file}'")
    for name in low:
        print(f"{package.name} {package.version} now needs {name} {packages[name].version}")


def in_order(packages):
    """Each package after those it depends on."""
    result, names = [], {package.name for package in packages}
    while names:
        ready = [package for package in packages
                 if package.name in names and not names & package.requirements.keys()]
        if not ready:
            fail(f"these packages depend on each other: {', '.join(sorted(names))}")
        result += ready
        names -= {package.name for package in ready}
    return result


def git(*arguments, directory=ROOT):
    return subprocess.run(["git", *arguments], cwd=directory, check=True, stdout=subprocess.PIPE).stdout


def check_clean(directory):
    if git("status", "--porcelain", directory=directory):
        fail(f"'{directory}' has changes that are not committed")


def copy_committed(target):
    """Only what is in Git can be released, and not what happens to lie around."""
    with tarfile.open(fileobj=io.BytesIO(git("archive", "HEAD", "packages"))) as archive:
        archive.extractall(target, filter="data")


def copy_website(site, repository):
    """A local repository with everything that is published, for `cxx publish`."""
    for index in sorted((site / "index").glob("*.toml")):
        (repository / "index").mkdir(parents=True, exist_ok=True)
        (repository / "index" / index.name).write_bytes(index.read_bytes())
        for entry in tomllib.loads(index.read_text())["version"]:
            name, version = index.stem, entry["version"]
            target = repository / "packages" / name / version
            with zipfile.ZipFile(site / "packages" / name / f"{version}.zip") as archive:
                archive.extractall(target.parent)
            (target.parent / f"{name}-{version}").rename(target)
            if checksum(target) != entry["checksum"]:
                fail(f"the archive of {name} {version} does not match its checksum")


def make_site(site):
    if not (site / ".git").exists():
        fail(f"'{site}' is not a clone of the website")
    check_clean(ROOT)
    check_clean(site)
    tool = pathlib.Path(os.environ.get("CXX_TOOL", ROOT / "tool/build/cxx")).resolve()
    with tempfile.TemporaryDirectory() as temporary:
        source, home = pathlib.Path(temporary, "source"), pathlib.Path(temporary, "home")
        repository = home / "repo"
        repository.mkdir(parents=True)
        (home / "config.toml").write_text(f'[repository]\ndefault = "{repository}"\n')
        copy_committed(source)
        packages = read_packages(source)
        indexes = read_indexes(str(site), packages)
        check(packages, indexes)
        if not shutil.which("pandoc") and any((source / "packages").glob("*/README.md")):
            fail("the manuals need the program 'pandoc'; docs/toolchain.md")
        new = in_order(new_packages(packages, indexes))
        for package in new:
            if low := low_requirements(package, packages):
                fail(f"{package.name} needs the present version of '{low[0]}'; "
                     "run 'tool/release.py prepare' and commit")
        if not new:
            print("There is nothing new")
            return
        copy_website(site, repository)

        def run(package, *arguments):
            result = subprocess.run([tool, *arguments], cwd=package.directory,
                                    env={**os.environ, "CXX_HOME": str(home)},
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            if result.returncode != 0 or "warning:" in result.stdout:
                fail(f"'cxx {' '.join(arguments)}' has failed for {package.name}:\n{result.stdout}")
            print(f"{package.name} {package.version}: {arguments[0]} is good", flush=True)

        # With the workspace, because packages need `test` for their tests, which needs some of them.
        for package in new:
            run(package, "publish")
        # Then without it, as for everybody else: with the lowest versions that they ask for.
        (source / "packages/workspace.toml").unlink(missing_ok=True)
        with concurrent.futures.ThreadPoolExecutor(3) as pool:
            list(pool.map(lambda package: run(package, "build"), new))
        # Make everything in a copy first: a page that fails must not leave half of a release.
        trial = pathlib.Path(temporary, "site")
        shutil.copytree(site, trial, ignore=shutil.ignore_patterns(".git"))
        for target in (trial, site):
            quiet = {"stdout": subprocess.DEVNULL} if target == trial else {}
            for command in (["make-site.py", repository, target], ["make-manuals.py", target]):
                if subprocess.run([sys.executable, ROOT / "tool" / command[0], *command[1:]], **quiet).returncode:
                    fail(f"{command[0]} has failed")
    print(f"Look at the changes in '{site}', then commit and push them there. "
          "From then on, these versions can never change.")


def tag(repository):
    check_clean(ROOT)
    existing = set(git("tag").decode().split())
    packages = read_packages(ROOT)
    count = 0
    for name, published in read_indexes(repository, packages).items():
        package = packages[name]
        title = f"{name}-{package.version}"
        for entry in published:
            if entry["version"] != package.version or title in existing:
                continue
            if entry["checksum"] != checksum(package.directory):
                fail(f"{title} was published with other contents than in this commit")
            git("tag", title)
            count += 1
    print(f"{count} new tags; 'git push --tags' sends them")


def main():
    command, *rest = sys.argv[1:] or [""]
    if command not in ("check", "prepare", "site", "tag") or len(rest) > 1 or (command == "site" and not rest):
        sys.exit(__doc__.split("\n\n")[1])
    repository = rest[0] if rest else WEBSITE
    if "://" not in repository and not pathlib.Path(repository).is_dir():
        fail(f"there is no directory '{repository}'")
    if command == "site":
        return make_site(pathlib.Path(repository).resolve())
    if command == "tag":
        return tag(repository)
    packages = read_packages(ROOT)
    indexes = read_indexes(repository, packages)
    if command == "prepare":
        for package in new_packages(packages, indexes):
            raise_requirements(package, packages)
        packages = read_packages(ROOT)
    check(packages, indexes)
    new = [f"{package.name} {package.version}" for package in new_packages(packages, indexes)]
    print(f"All versions are right. New: {', '.join(new) or 'none'}")


main()
