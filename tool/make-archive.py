#!/usr/bin/env python3
"""Put the finished tool into an archive that others can download.

    tool/make-archive.py <directory>

The program is tool/build/cxx, which tool/bootstrap/bootstrap.sh builds. The archive has the name of
the system as `uname` prints it, such as cxx-Linux-x86_64.tar.gz, and the licenses of everything in
the program. The same program always gives the same archive. Needs Python 3.11.
"""

import gzip
import io
import os
import pathlib
import re
import subprocess
import sys
import tarfile
import tomllib

ROOT = pathlib.Path(__file__).resolve().parent.parent
OLDEST_MACOS = "14.4"  # as in docs/toolchain.md


def fail(message):
    sys.exit(f"error: {message}")


def output(*command):
    return subprocess.run(command, check=True, capture_output=True, text=True).stdout


def check(program, system):
    """The program must also run on other computers than this one."""
    version = tomllib.loads((ROOT / "tool/cxx.toml").read_text())["package"]["version"]
    if (printed := output(program, "--version").strip()) != f"cxx {version}":
        fail(f"the program is '{printed}', but cxx.toml has version {version}")
    if system == "Darwin":
        oldest = re.search(r"minos (\S+)", output("otool", "-l", program))[1]
        if oldest != OLDEST_MACOS:
            fail(f"the program needs macOS {oldest}, and not {OLDEST_MACOS}")
        libraries = [line.split()[0] for line in output("otool", "-L", program).splitlines()[1:]]
        if libraries != ["/usr/lib/libSystem.B.dylib"]:
            fail(f"the program needs these libraries: {', '.join(libraries)}")
    elif "INTERP" in output("readelf", "--program-headers", "--wide", program):
        fail("the program is not static")


def contents(program):
    """Names, permissions and data of all files."""
    yield "cxx", 0o755, program.read_bytes()
    license = (ROOT / "LICENSE").read_bytes()
    yield "LICENSE", 0o644, license
    # Some packages are ported from other projects.
    for file in sorted((ROOT / "packages").glob("*/LICENSE")):
        if (data := file.read_bytes()) != license:
            yield f"licenses/{file.parent.name}", 0o644, data


def main():
    if len(sys.argv) != 2 or sys.argv[1].startswith("-"):
        sys.exit("usage: tool/make-archive.py <directory>")
    program = ROOT / "tool/build/cxx"
    if not program.exists():
        fail(f"'{program}' is missing; run tool/bootstrap/bootstrap.sh")
    system = os.uname().sysname
    check(program, system)
    data = io.BytesIO()
    # Without times, owners and the name of a file, only the contents matter.
    with gzip.GzipFile(filename="", fileobj=data, mode="wb", mtime=0) as packed:
        with tarfile.open(fileobj=packed, mode="w", format=tarfile.USTAR_FORMAT) as archive:
            for name, mode, text in contents(program):
                entry = tarfile.TarInfo(name)
                entry.mode, entry.size = mode, len(text)
                archive.addfile(entry, io.BytesIO(text))
    target = pathlib.Path(sys.argv[1], f"cxx-{system}-{os.uname().machine}.tar.gz")
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(data.getvalue())
    print(f"Made {target}, {len(data.getvalue()) // 1024} KB")


main()
