#!/usr/bin/env python3
# Tests the package json with the files of JSONTestSuite.
#
#   git clone https://github.com/nst/JSONTestSuite <directory>
#   packages/json/tests/suite.py <directory>
#
# Uses examples/format.cpp. CXX_TOOL selects the cxx program.
import concurrent.futures
import json
import os
import subprocess
import sys

if len(sys.argv) != 2:
    sys.exit("usage: suite.py <directory with JSONTestSuite>")
package = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
cxx = os.environ.get("CXX_TOOL", os.path.join(package, "../../tool/build/cxx"))
subprocess.run([cxx, "run", "--release", "--example", "format"], cwd=package, stdout=subprocess.DEVNULL, check=True)
program = os.path.join(package, "build/example-release/format")
files = os.path.join(sys.argv[1], "test_parsing")


def test(name):
    path = os.path.join(files, name)
    for mode in [], ["line"]:
        result = subprocess.run([program, path, *mode], stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=20)
        if result.returncode not in (0, 1):
            return f"status {result.returncode}"
        # Names with "i" may be accepted or not.
        if name[0] == "y" and result.returncode or name[0] == "n" and not result.returncode:
            return f"status {result.returncode} {result.stderr.decode()}"
        if result.returncode == 0:
            with open(path, "rb") as file:
                if json.loads(result.stdout) != json.loads(file.read()):
                    return f"another value: {result.stdout[:200]}"


failed = 0
names = sorted(os.listdir(files))
with concurrent.futures.ThreadPoolExecutor(8) as pool:
    for name, problem in zip(names, pool.map(test, names)):
        if problem:
            failed += 1
            print(f"FAILED {name}: {problem}")
print(f"{len(names)} files, {failed} failed")
sys.exit(failed > 0 or not names)
