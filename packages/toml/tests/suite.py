#!/usr/bin/env python3
# Tests the package toml with the files of toml-test, for TOML 1.1.
#
#   git clone https://github.com/toml-lang/toml-test <directory>
#   packages/toml/tests/suite.py <directory>
#
# Uses examples/to_json.cpp. CXX_TOOL selects the cxx program.
import concurrent.futures
import json
import os
import re
import subprocess
import sys

if len(sys.argv) != 2:
    sys.exit("usage: suite.py <directory with toml-test>")
package = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
cxx = os.environ.get("CXX_TOOL", os.path.join(package, "../../tool/build/cxx"))
subprocess.run([cxx, "run", "--release", "--example", "to_json"], cwd=package, stdout=subprocess.DEVNULL, check=True)
program = os.path.join(package, "build/example-release/to_json")
files = os.path.join(sys.argv[1], "tests")


def normal(value):
    """The same for all ways to write a value."""
    if isinstance(value, list):
        return [normal(item) for item in value]
    if set(value) != {"type", "value"} or not isinstance(value["type"], str):
        return {key: normal(item) for key, item in value.items()}
    kind, text = value["type"], value["value"]
    if kind == "float":
        number = float(text)
        text = "nan" if number != number else number
    elif kind.startswith(("date", "time")):
        text = text.upper().replace(" ", "T")
        text = re.sub(r"(\.\d*?)0+(?!\d)", r"\1", text).replace("+00:00", "Z")
        text = re.sub(r"\.(?!\d)", "", text)
    return kind, text


def test(name):
    path = os.path.join(files, name)
    result = subprocess.run([program, path], stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=20)
    if result.returncode not in (0, 1):
        return f"status {result.returncode}"
    if name.startswith("invalid/"):
        return None if result.returncode else f"was accepted: {result.stdout.decode()[:200]}"
    if result.returncode:
        return result.stderr.decode()
    with open(path[:-5] + ".json", "rb") as file:
        expected = normal(json.load(file))
    found = normal(json.loads(result.stdout))
    return None if found == expected else f"\n  found    {found}\n  expected {expected}"


with open(os.path.join(files, "files-toml-1.1.0")) as file:
    names = [line for line in file.read().split() if line.endswith(".toml")]
failed = 0
with concurrent.futures.ThreadPoolExecutor(8) as pool:
    for name, problem in zip(names, pool.map(test, names)):
        if problem:
            failed += 1
            print(f"FAILED {name}: {problem.strip()}")
print(f"{len(names)} files, {failed} failed")
sys.exit(failed > 0 or not names)
