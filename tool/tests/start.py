#!/usr/bin/env python3
"""Do what docs/start.md says, and compare the results with what it promises.

    tool/tests/start.py              with the cxx program in CXX_TOOL, or else tool/build/cxx
    tool/tests/start.py --download   with the released one, as the text says
    tool/tests/start.py --install    also install Clang and Ninja. Changes the system!

The home directory is an empty temporary one, and packages come from the web. The blocks in the text:

    sh                  commands; they must succeed, or fail with `sh fails`
    text                what the commands above print, without the messages of downloads
    cpp <file>          the new contents of a file; also toml
    cpp <file> add      the same, but added to its end
    cpp <file> function the new version of the function with the same first line
    cpp                 what src/main.cpp contains at this moment

Needs Python 3.11.
"""

import os
import pathlib
import re
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent.parent
TEXT = ROOT / "docs/start.md"


def system():
    """The title of the section about this system."""
    if os.uname().sysname == "Darwin":
        return "macOS"
    release = pathlib.Path("/etc/os-release").read_text()
    return {"debian": "Debian", "ubuntu": "Ubuntu"}[re.search(r"^ID=(\w+)", release, re.M)[1]]


class Block:
    def __init__(self, line, section, subsection, info):
        self.line, self.section, self.subsection = line, section, subsection
        self.language, *self.words = info.split()
        self.text = ""


def read_blocks():
    blocks, section, subsection, is_open = [], "", "", False
    for number, line in enumerate(TEXT.read_text().splitlines(keepends=True), 1):
        if line.startswith("```"):
            if not is_open:
                blocks.append(Block(number, section, subsection, line[3:]))
            is_open = not is_open
        elif is_open:
            blocks[-1].text += line
        elif line.startswith("## "):
            section, subsection = line[3:].strip(), ""
        elif line.startswith("### "):
            subsection = line[4:].strip()
    return blocks


def fail(block, message):
    sys.exit(f"{TEXT.relative_to(ROOT)}:{block.line}: error: {message}")


class Reader:
    """Somebody with an empty home directory and one terminal."""
    def __init__(self, home):
        self.home = self.directory = home
        self.environment = {**os.environ, "HOME": str(home)}
        for name in ("CXX_HOME", "CXX_LLVM"):
            self.environment.pop(name, None)
        self.output = None

    def run(self, block):
        # The next block continues with the directory and the variables of this one.
        state = self.home / ".state"
        state.unlink(missing_ok=True)
        script = f"trap 'pwd >\"{state}\"; env -0 >>\"{state}\"' EXIT\nset -eo pipefail\n{block.text}"
        result = subprocess.run(["bash", "-c", script], cwd=self.directory, env=self.environment,
                                stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        print(f"$ {block.text}{result.stdout}", flush=True)
        if (result.returncode != 0) != (block.words == ["fails"]):
            fail(block, f"the commands returned {result.returncode}")
        directory, variables = state.read_text().split("\n", 1)
        self.directory = pathlib.Path(directory)
        self.environment = dict(item.split("=", 1) for item in variables.split("\0") if item)
        text = re.sub(r"^(Downloading |\[\d+/\d+\] ).*\n", "", result.stdout, flags=re.M)
        self.output = text.replace(str(self.home), "/home/ann")

    def compare(self, block):
        if self.output != block.text:
            fail(block, f"the output is not as in the text:\n{self.output}")

    def write(self, block):
        file = self.directory / (block.words or ["src/main.cpp"])[0]
        if not block.words:
            if file.read_text() != block.text:
                fail(block, f"{file.name} is not as in the text")
            return
        text = block.text
        match block.words[1:]:
            case ["add"]:
                text = file.read_text() + text
            case ["function"]:
                before, first, rest = file.read_text().partition(text.splitlines(keepends=True)[0])
                if not first:
                    fail(block, f"there is no such function in {file.name}")
                text = before + text + rest.split("\n}\n", 1)[1]
            case [_, *_]:
                fail(block, "the words after ``` are not known")
        file.parent.mkdir(exist_ok=True)
        file.write_text(text)


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else ""
    if len(sys.argv) > 2 or mode not in ("", "--download", "--install"):
        sys.exit(__doc__.split("\n\n")[1])
    with tempfile.TemporaryDirectory() as temporary:
        home = pathlib.Path(temporary).resolve()
        reader = Reader(home)
        if not mode:
            tool = pathlib.Path(os.environ.get("CXX_TOOL", ROOT / "tool/build/cxx")).resolve()
            (home / "bin").mkdir()
            (home / "bin/cxx").symlink_to(tool)
            reader.environment["PATH"] = f"{home}/bin:{reader.environment['PATH']}"
        for block in read_blocks():
            if block.section == "Install Clang and Ninja" and (mode != "--install" or block.subsection != system()):
                continue
            if block.section == "Install `cxx`" and not mode:
                continue
            if block.language == "sh":
                reader.run(block)
            elif block.language == "text":
                reader.compare(block)
            else:
                reader.write(block)
    print("Everything is as in docs/start.md")


main()
