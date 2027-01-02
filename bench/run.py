#!/usr/bin/env python3
# Measures the library, and compares it with libc++, zlib and OpenSSL.
#
#   bench/run.py [filter]       the tasks whose names contain the filter
#   bench/run.py --build        a build of a package with 200 files
#
# docs/speed.md has the results. CXX_TOOL selects the cxx program. Needs the original zlib and OpenSSL,
# where ZLIB and OPENSSL are their directories with include/ and lib/; without them, those of the
# system are used.
import os
import pathlib
import platform
import random
import shutil
import subprocess
import sys
import time

here = pathlib.Path(__file__).resolve().parent
cxx = os.environ.get("CXX_TOOL", str(here / "../tool/build/cxx"))
data = here / "build/data"
build = here / "build/project"


def find_clang():
    for directory in os.environ.get("CXX_LLVM"), "/opt/homebrew/opt/llvm/bin", "/usr/local/opt/llvm/bin", "/usr/lib/llvm-23/bin":
        if directory and os.path.exists(f"{directory}/clang++"):
            return f"{directory}/clang++"
    sys.exit("error: LLVM is not found; CXX_LLVM can name its directory 'bin'")


def make_data():
    """The same files every time."""
    if (data / "greek").exists():
        return
    (data / "small").mkdir(parents=True, exist_ok=True)
    source = random.Random(1)
    words = ["".join(source.choices("etaoinshrdlucmfwypvbgkjqxz", range(26, 0, -1), k=source.randint(2, 9))) for _ in range(3000)]
    weights = [1 / (i + 1) for i in range(len(words))]
    lines = [" ".join(source.choices(words, weights, k=source.randint(0, 14))) for _ in range(200000)]
    text = "\n".join(lines)
    (data / "text").write_text(text + "\nnot there ~\n")
    greek = text[:3000000].translate({ord("a") + i: ord("α") + i for i in range(24)})
    (data / "greek").write_text(greek)
    for i in range(1000):
        (data / "small" / str(i)).write_text(text[i * 2000:i * 2000 + 1500])


def compile_programs():
    subprocess.run([cxx, "build", "--release"], cwd=here, check=True, stdout=subprocess.DEVNULL)
    options = []
    for name in "zlib", "openssl":
        directory = os.environ.get(name.upper(), f"/opt/homebrew/opt/{name}")
        if os.path.exists(directory):
            options += [f"-I{directory}/include", f"-L{directory}/lib", f"-Wl,-rpath,{directory}/lib"]
    target = here / "build/reference"
    subprocess.run([find_clang(), "-std=c++23", "-O2", "-Wall", *options, str(here / "reference/main.cpp"), "-o", str(target), "-lz", "-lcrypto"], check=True)
    return here / "build/release/bench", target


def run(program, pattern):
    output = subprocess.run([program, data, pattern], check=True, stdout=subprocess.PIPE, text=True).stdout
    return {name: (int(duration), result) for name, duration, result in (line.split("\t") for line in output.splitlines())}


def compare(pattern):
    make_data()
    programs = compile_programs()
    best = [{}, {}]
    for _ in range(3):  # alternating, so that other work on the computer matters less
        for program, results in zip(programs, best):
            for name, (duration, result) in run(program, pattern).items():
                if name in results and results[name][1] != result:
                    sys.exit(f"error: '{name}' gives another result each time")
                results[name] = (min(duration, results.get(name, (duration,))[0]), result)
    print("| Task | cxx | the other | |\n|---|---:|---:|---:|")
    for name, (duration, result) in best[0].items():
        other = best[1].get(name)
        if other and other[1] != result:
            sys.exit(f"error: '{name}' gives {result} here, and {other[1]} there")
        print(f"| {name} | {duration / 1e6:.2f} ms | " + (f"{other[0] / 1e6:.2f} ms | {duration / other[0]:.2f} |" if other else "| |"))


def measure_build():
    """A package with 200 modules in 10 layers, where each imports three of the layer below."""
    shutil.rmtree(build, ignore_errors=True)
    (build / "src").mkdir(parents=True)
    (build / "cxx.toml").write_text('[package]\nname = "big"\nversion = "0.1.0"\n\n[dependencies]\ncore = "0.1"\ncollections = "0.1"\n'
                                    'fmt = "0.1"\nio = "0.1"\ntext = "0.1"\n')
    (build / "workspace.toml").write_text(f'directories = ["{here.parent}/packages"]\n')
    names = [f"part{i}" for i in range(199)]
    for i, name in enumerate(names):
        below = [names[(i // 20 - 1) * 20 + (i * 7 + k * 3) % 20] for k in range(3)] if i >= 20 else []
        imports = "".join(f"import :{other};\n" for other in dict.fromkeys(below))
        calls = "".join(f" + {other}(n)" for other in dict.fromkeys(below))
        (build / f"src/{name}.cppm").write_text(f"""export module big:{name};
import core;
import collections;
import fmt;
import text;
{imports}
export namespace big {{
inline core::usize {name}(int n) {{
    collections::Map<text::String, int> map;
    for (int i = 0; i < n; i++)
        map.insert(fmt::format("{{}} {{}}", i, "{name}"), i);
    return map.size(){calls};
}}
}}
""")
    (build / "src/lib.cppm").write_text("export module big;\n" + "".join(f"export import :{name};\n" for name in names))

    def timed(title, *command):
        start = time.monotonic()
        subprocess.run(command, cwd=build, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        print(f"| {title} | {time.monotonic() - start:.2f} s |", flush=True)

    print("| Build of 200 files | |\n|---|---:|")
    timed("Everything, with the library", cxx, "build")
    for name in names:
        os.utime(build / f"src/{name}.cppm")
    timed("Nothing has changed, but all files have a new date", cxx, "build")
    timed("Nothing has changed", cxx, "build")
    timed("The same, only Ninja", "ninja", "-f", "build/debug/build.ninja")
    for title, name in ("One file that nobody imports has changed", "part198"), ("One file at the bottom has changed", "part0"):
        with open(build / f"src/{name}.cppm", "a") as file:
            file.write(f"int changed_{name}() {{ return 1; }}\n")
        timed(title, cxx, "build")


if sys.argv[1:] == ["--build"]:
    measure_build()
else:
    print(f"{platform.platform()}, {os.cpu_count()} processors")
    compare(sys.argv[1] if len(sys.argv) > 1 else "")
