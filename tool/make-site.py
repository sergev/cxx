#!/usr/bin/env python3
"""Turn a local repository into the files of a remote one, for any web server.

    tool/make-site.py <repository> <directory>

The format is described in docs/repository.md. Archives that exist already are kept, because
published versions never change. So the directory can be the one that a web server uses: a new index
appears only after all archives that it mentions. Needs Python 3.11.
"""

import hashlib
import os
import pathlib
import sys
import tomllib
import zipfile


def fail(message):
    sys.exit(f"error: {message}")


def package_files(directory):
    """The files and their paths in the package, sorted as for the checksum."""
    files = [path for path in directory.rglob("*") if path.is_symlink() or not path.is_dir()]
    for path in files:
        if path.is_symlink() or not path.is_file():
            fail(f"'{path}' is not an ordinary file")
    names = [(path.relative_to(directory).as_posix(), path) for path in files]
    return sorted(names, key=lambda item: item[0].encode())


def replace(path, data):
    """Write a file in one step, so that nobody sees a part of it."""
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_name(path.name + ".tmp")
    temporary.write_bytes(data)
    os.replace(temporary, path)


def make_archive(source, name, version, checksum, target):
    lines = hashlib.sha256()
    target.parent.mkdir(parents=True, exist_ok=True)
    temporary = target.with_name(target.name + ".tmp")
    with zipfile.ZipFile(temporary, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for path, file in package_files(source):
            data = file.read_bytes()
            lines.update(f"{hashlib.sha256(data).hexdigest()}  {path}\n".encode())
            # Without the time, the same package always gives the same archive.
            entry = zipfile.ZipInfo(f"{name}-{version}/{path}")
            entry.create_system = 3
            entry.external_attr = 0o100644 << 16
            entry.compress_type = zipfile.ZIP_DEFLATED
            archive.writestr(entry, data)
    if checksum != f"sha256:{lines.hexdigest()}":
        temporary.unlink()
        fail(f"the files in '{source}' do not match the checksum in the index")
    os.replace(temporary, target)


def main():
    if len(sys.argv) != 3:
        sys.exit("usage: tool/make-site.py <repository> <directory>")
    repository, site = map(pathlib.Path, sys.argv[1:])
    indexes = sorted((repository / "index").glob("*.toml"))
    if not indexes:
        fail(f"there are no packages in '{repository}'")
    contents = {index: index.read_bytes() for index in indexes}
    made = 0
    for index, data in contents.items():
        name = index.stem
        for entry in tomllib.loads(data.decode())["version"]:
            version = entry["version"]
            target = site / "packages" / name / f"{version}.zip"
            if not target.exists():
                source = repository / "packages" / name / version
                make_archive(source, name, version, entry["checksum"], target)
                made += 1
    for index, data in contents.items():
        replace(site / "index" / index.name, data)
    print(f"{len(contents)} packages, {made} new archives in '{site}'")


main()
