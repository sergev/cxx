#!/usr/bin/env python3
"""Check the manuals of the library packages: packages/<name>/README.md.

    packages/manuals.py [<name>...]          check these manuals, or all
    packages/manuals.py --names <name>...    only list what the manuals must mention

A manual must mention every exported name, its examples must compile, and its links must lead
somewhere. docs/style.md has the rules, under "Manuals". CXX_TOOL selects the cxx program. Needs
Python 3.11.
"""

import concurrent.futures
import os
import pathlib
import re
import subprocess
import sys

PACKAGES = pathlib.Path(__file__).resolve().parent
# Kept between runs, so that only changed examples are compiled again.
WORK = PACKAGES.parent / "tool/build/manuals"
NAMES = sorted(file.parent.name for file in PACKAGES.glob("*/cxx.toml"))

# Used by the language or by other packages, and not called by name.
IMPLIED = {"begin", "end", "Iterator", "hash_to", "format_to"}
# Exported only because something else needs them.
INTERNAL = {
    "collections": {"Range", "Part", "entry"},  # what begin(), keys() and values() return
}

problems = []


def fail(message):
    sys.exit(f"error: {message}")


def problem(file, line, message):
    problems.append(f"{os.path.relpath(file)}:{line}: error: {message}")


# ---- Exported names ----

def skip_brackets(text, opening, closing):
    """What follows the first pair of brackets."""
    depth = 0
    for i, character in enumerate(text):
        # The ">" of "->" and ">=" is no bracket.
        if character == opening:
            depth += 1
        elif character == closing and text[i - 1:i] != "-" and text[i + 1:i + 2] != "=":
            depth -= 1
            if depth == 0:
                return text[i + 1:].lstrip()
    return ""


def declared_names(text):
    """The names that a declaration introduces, and the word it starts with."""
    text = re.sub(r'"(\\.|[^"\\])*"', '""', text).strip().replace("decltype(auto)", "auto")
    while True:
        if text.startswith("template"):
            text = skip_brackets(text, "<", ">")
        elif text.startswith("[["):
            text = text[text.index("]]") + 2:].lstrip()
        elif match := re.match(r"(&&|\|\||requires\b)\s*!?(?=[\w(])", text):
            # A condition is a name with arguments, or something in brackets.
            text = text[match.end():]
            if text.startswith("("):
                text = skip_brackets(text, "(", ")")
            else:
                text = re.sub(r"^[\w:]+\s*", "", text)
                if text.startswith("<"):
                    text = skip_brackets(text, "<", ">")
        elif match := re.match(r"(constexpr|consteval|inline|static|explicit|virtual|extern|thread_local)\b\s*", text):
            text = text[match.end():]
        else:
            break
    if match := re.match(r"(class|struct|union|concept|enum class|enum)\s+(?:\[\[\w+\]\]\s*)?(\w+)", text):
        return match[1], [match[2]]
    if match := re.match(r"using\s+(\w+)\s*=", text):
        return "using", [match[1]]
    if re.match(r"(using|friend|static_assert|namespace|public|private|protected|return|typedef)\b|[~}#:]|$", text):
        return "", []
    if "operator" in re.split(r"[={;]", text)[0]:
        return "", []
    if match := re.match(r"[\w:]+(?:<.*>)?[ *&]+((?:\w+, )+\w+);", text):
        return "value", match[1].split(", ")
    head = re.split(r"[({=;]", text)[0]
    if re.search(r"\w+(<.*>)?::\w+\s*$", head):
        return "", []  # a member that was declared before
    if match := re.search(r"(\w+)\s*(\[[^\]]*\])?\s*$", head):
        # A name alone is a constructor.
        if head.strip() != match[1]:
            return "value", [match[1]]
    return "", []


def statements(lines, indentation):
    """Declarations at this indentation, without comments and bodies."""
    prefix, result = " " * indentation, []
    current, number = "", 0
    for index, line in lines:
        code = re.sub(r"\s*//.*", "", line)
        if not code.strip():
            continue
        inside = len(code) - len(code.lstrip()) > indentation
        if inside and not current:
            continue
        if not inside and not current and code.startswith(prefix):
            number = index
        if code.startswith(prefix):
            current += " " + code.strip()
        if re.search(r"[;{}:]\s*$", code) or "{" in code:
            result.append((number, current.strip()))
            current = ""
    return result


def class_members(lines, start, kind, name):
    """(line, name) of everything public in the class that starts there."""
    body, is_public, members = [], kind != "class", []
    for index, line in lines[start:]:
        if re.match(r"};|}$", line):
            break
        if re.match(r"(public|private|protected):", line):
            is_public = line.startswith("public")
        elif is_public and line.startswith(" "):
            body.append((index, line))
    if kind.startswith("enum"):
        for index, line in body:
            members += [(index, word) for word in
                        re.findall(r"(\w+)\s*(?:=[^,]*)?(?:,|$)", re.sub(r"\s*//.*", "", line))]
        return members
    for index, text in statements(body, 4):
        members += [(index, word) for word in declared_names(text)[1] if word != name]
        if match := re.search(r"\benum class \w+[^{]*\{([^}]*)\}", text):
            members += [(index, word) for word in re.findall(r"(\w+)\s*(?:=[^,]*)?(?:,|$)", match[1])]
    return members


def exported_names(name):
    """(file, line, type or "", name) of everything that `import name;` makes visible."""
    source = PACKAGES / name / "src"
    library = (source / "lib.cppm").read_text()
    files = {source / "lib.cppm"}
    visible = set(re.findall(r"^export import :(\w+);", library, re.M))
    for file in source.rglob("*.cppm"):
        if match := re.search(r"^export module \w+:(\w+);", file.read_text(), re.M):
            if match[1] in visible:
                files.add(file)
    result = {}
    for file in sorted(files):
        lines, depth = [], 0
        for index, line in enumerate(file.read_text().splitlines(), 1):
            if line.startswith("export namespace") or depth and line.startswith("namespace"):
                depth += 1
            elif re.match(r"}  // namespace", line):
                depth = max(depth - 1, 0)
            elif depth:
                lines.append((index, line))
        for index, text in statements(lines, 0):
            kind, names = declared_names(text)
            for word in names:
                result.setdefault(("", word), (file, index))
                if kind not in ("class", "struct", "enum class", "enum") or text.endswith(";") and "{" not in text:
                    continue
                if inner := re.search(r"\{(.*)\}", text):
                    members = [(index, item) for item in re.findall(r"(\w+)\s*(?:=[^,]*)?(?:,|$)", inner[1])] \
                        if kind.startswith("enum") else \
                        [(index, item) for part in inner[1].split(";") for item in declared_names(part + ";")[1]]
                else:
                    start = next(i for i, (number, _) in enumerate(lines) if number == index)
                    members = class_members(lines, start + 1, kind, word)
                for number, member in members:
                    result.setdefault((word, member), (file, number))
    return [(file, line, owner, word) for (owner, word), (file, line) in result.items()
            if word not in IMPLIED | INTERNAL.get(name, set()) and not word.endswith("_")]


# ---- Manuals ----

class Block:
    def __init__(self, info, line):
        self.info, self.line, self.lines = info, line, []


class Manual:
    def __init__(self, name):
        self.name, self.file = name, PACKAGES / name / "README.md"
        self.blocks, self.text = [], []  # the text has empty lines in place of the blocks
        self.headings = []               # (line, level, text)
        block = None
        for number, line in enumerate(self.file.read_text().splitlines(), 1):
            if line.startswith("```"):
                if block:
                    block = None
                else:
                    block = Block(line[3:].strip(), number)
                    self.blocks.append(block)
                self.text.append("")
            elif block:
                block.lines.append(line)
                self.text.append("")
            else:
                self.text.append(line)
                if match := re.match(r"(#+) (.*)", line):
                    self.headings.append((number, len(match[1]), match[2]))
        if block:
            fail(f"{self.file}:{block.line}: the block has no end")

    def words(self, start=1, end=None):
        """All names in code between two lines."""
        end = end or len(self.text) + 1
        code = [span for line in self.text[start - 1:end - 1] for span in re.findall(r"`([^`]+)`", line)]
        code += [line for block in self.blocks if start <= block.line < end
                 and block.info.startswith("cpp") for line in block.lines]
        return set(re.findall(r"\w+", "\n".join(code)))

    def sections(self, name):
        """The words in the sections with this name in code in their headings. None without any."""
        words = None
        for index, (line, level, text) in enumerate(self.headings):
            if name in re.findall(r"\w+", " ".join(re.findall(r"`([^`]+)`", text))) and level > 1:
                end = next((number for number, other, _ in self.headings[index + 1:] if other <= level), None)
                words = (words or set()) | self.words(line, end)
        return words

    def anchors(self):
        return {re.sub(r"[^\w\- ]", "", text.lower()).replace(" ", "-") for _, _, text in self.headings}


def check_names(manual):
    everything = manual.words()
    for file, line, owner, word in exported_names(manual.name):
        if not owner:
            if word not in everything:
                problem(file, line, f"the manual does not mention '{word}'")
            continue
        words = manual.sections(owner)
        if word not in (everything if words is None else words):
            problem(file, line, f"the manual does not mention '{word}' of '{owner}'"
                    + ("" if words is None else " in its section"))


def check_links(manual):
    used = set()
    for number, line in enumerate(manual.text, 1):
        if len(line) > 100 and not line.startswith("|"):
            problem(manual.file, number, "the line has more than 100 characters")
        prose = re.sub(r"`[^`]*`", "code", line)
        if re.search(r"<[a-zA-Z/!?]", prose):
            problem(manual.file, number, "HTML is not allowed, and the website would show it as text")
        for is_picture, alternative, target in re.findall(r"(!?)\[([^\]]*)\]\(([^)]*)\)", prose):
            if target.startswith("https://"):
                continue
            path, _, anchor = target.partition("#")
            file = (manual.file.parent / path).resolve() if path else manual.file
            if not file.is_file():
                problem(manual.file, number, f"there is no '{target}'")
            elif is_picture:
                used.add(file)
                if not alternative:
                    problem(manual.file, number, "the picture needs a text in its place")
            elif not re.fullmatch(r"(\.\./\w+/README\.md)?", path):
                problem(manual.file, number, f"only other manuals and https:// can be linked, not '{target}'")
            elif anchor and anchor not in Manual(file.parent.name).anchors():
                problem(manual.file, number, f"there is no heading for '{target}'")
    for file in sorted((manual.file.parent / "manual").glob("*")):
        if file not in used:
            problem(file, 1, "the manual does not show this picture")


# ---- Examples ----

def write(file, text):
    """Leaves files alone that are right, so that they are not compiled again."""
    file.parent.mkdir(parents=True, exist_ok=True)
    if not file.exists() or file.read_text() != text:
        file.write_text(text)


def check_examples(manuals):
    sources, programs, imports = {}, [], set()
    for manual in manuals:
        for index, block in enumerate(manual.blocks):
            if block.info == "cpp fragment" or not block.info.startswith("cpp"):
                if not block.info:
                    problem(manual.file, block.line, "the block needs a language, such as 'cpp' or 'text'")
                continue
            text = "\n".join(block.lines) + "\n"
            place = f'#line {block.line + 1} "{manual.file}"\n'
            name = f"{manual.name}_{index}"
            follower = manual.blocks[index + 1] if index + 1 < len(manual.blocks) else None
            is_next = follower and follower.info == "text" and \
                not "".join(manual.text[block.line - 1:follower.line - 1]).strip()
            output = follower if is_next else None
            if not text.startswith("import "):
                used = {manual.name, "core"} | {word for word in re.findall(r"\b(\w+)::", text) if word in NAMES}
                imports |= used
                lines = "".join(f"import {word};\n" for word in sorted(used))
                if output:
                    sources[f"examples/{name}.cpp"] = f"{lines}int main() {{\n{place}{text}}}\n"
                    programs.append((manual, block, name, output))
                else:
                    sources[f"src/{name}.cpp"] = (f"module manual;\n{lines}[[maybe_unused]] static void example() "
                                                  f"{{\n{place}{text}}}\n")
                continue
            imports |= set(re.findall(r"^import (\w+);", text, re.M))
            if re.search(r"^int main\(", text, re.M):
                sources[f"examples/{name}.cpp"] = place + text
                programs.append((manual, block, name, output))
            else:
                # All files become one program, so the same names must not clash.
                lines = text.splitlines(keepends=True)
                start = next(i for i, line in enumerate(lines) if line.strip() and not line.startswith("import "))
                sources[f"src/{name}.cpp"] = (
                    f"module manual;\n{''.join(lines[:start])}namespace {name} {{\n"
                    f'#line {block.line + 1 + start} "{manual.file}"\n{"".join(lines[start:])}}}\n')
    requirements = "".join(f'{name} = "0.1"\n' for name in sorted(imports))
    sources["cxx.toml"] = f'[package]\nname = "manual"\nversion = "0.1.0"\n\n[dependencies]\n{requirements}'
    sources["workspace.toml"] = f'directories = ["{PACKAGES}"]\n'
    sources["src/lib.cppm"] = "export module manual;\n"
    for directory in ("src", "examples"):
        for file in (WORK / directory).glob("*"):
            if f"{directory}/{file.name}" not in sources:
                file.unlink()
    for name, text in sources.items():
        write(WORK / name, text)

    cxx = os.environ.get("CXX_TOOL", PACKAGES.parent / "tool/build/cxx")

    def run(*arguments):
        return subprocess.run([cxx, *arguments], cwd=WORK, env={**os.environ, "CXX_HOME": str(WORK / "home")},
                              stdin=subprocess.DEVNULL, capture_output=True, text=True)

    built = run("build")
    if built.returncode != 0:
        output = re.sub(r"^\[\d+/\d+\] .*\n", "", built.stdout + built.stderr, flags=re.M)
        problems.append(f"{output}error: the examples do not compile")
        return 0
    # Linking a program and starting it for the first time take longer than compiling it.
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        results = list(pool.map(lambda program: run("run", "--example", program[2]), programs))
    for (manual, block, name, output), result in zip(programs, results):
        if result.returncode != 0 and "error: the build failed" in result.stderr:
            problem(manual.file, block.line, f"the program cannot be built:\n{result.stdout}{result.stderr}")
            break  # the others probably have the same reason
        elif result.returncode != 0:
            problem(manual.file, block.line, f"the program ends with status {result.returncode}:\n"
                    f"{result.stdout}{result.stderr}")
        elif output and result.stdout.rstrip().split("\n") != [line.rstrip() for line in output.lines]:
            problem(manual.file, output.line, f"the program prints something else:\n{result.stdout}")
    return len(sources) - 3


def main():
    arguments = sys.argv[1:]
    is_list = arguments[:1] == ["--names"]
    names = arguments[1:] if is_list else arguments or NAMES
    for name in names:
        if name not in NAMES:
            fail(f"there is no package '{name}'" if name[:1] != "-" else __doc__.split("\n\n")[1])
    if is_list:
        for name in names:
            for _, _, owner, word in exported_names(name):
                print(f"{name}::{owner + '::' if owner else ''}{word}")
        return
    for name in names:
        if not (PACKAGES / name / "README.md").exists():
            problem(PACKAGES / name / "README.md", 1, "the package has no manual")
    manuals = [Manual(name) for name in names if (PACKAGES / name / "README.md").exists()]
    for manual in manuals:
        check_names(manual)
        check_links(manual)
    count = check_examples(manuals) if manuals else 0
    if problems:
        print("\n".join(problems), file=sys.stderr)
        fail("the manuals need corrections")
    print(f"{len(manuals)} manuals and {count} examples are good")


main()
