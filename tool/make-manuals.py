#!/usr/bin/env python3
"""Make the pages of the website: the front page, and the manuals of all packages.

    tool/make-manuals.py <site>                 from the packages that are published there
    tool/make-manuals.py --preview <directory>  from packages/, as they are now

A manual is the README.md of a package, with pictures in manual/. The page shows the newest version
that is not yanked. Nothing changes if a page cannot be made. tool/site/ has the parts that all pages
share. Needs Python 3.11, and pandoc if any package has a manual.
"""

import html
import json
import pathlib
import re
import subprocess
import sys
import tomllib
import zipfile

TOOL = pathlib.Path(__file__).resolve().parent
PARTS = TOOL / "site"
GROUPS = {
    "Base": ["core", "alloc", "text", "collections", "algo", "fmt", "math", "test"],
    "System": ["sys", "io", "fs", "env", "cli", "process", "time", "sync", "thread", "random"],
    "Data": ["regex", "json", "toml", "zlib", "crypto"],
    "Network": ["net", "x509", "tls", "http"],
}


def fail(message):
    sys.exit(f"error: {message}")


def numbers(version):
    return tuple(int(part) for part in version.split("."))


class Package:
    """`files` has the manifest, the manual and its pictures, by their paths in the package."""
    def __init__(self, files):
        self.files = files
        manifest = tomllib.loads(files["cxx.toml"].decode())["package"]
        self.name, self.version = manifest["name"], manifest["version"]
        self.description = manifest.get("description", "")
        self.manual = files.get("README.md", b"").decode()


def is_needed(path):
    return path in ("cxx.toml", "README.md") or re.fullmatch(r"manual/[^/]+\.svg", path)


def published_packages(site):
    for index in sorted((site / "index").glob("*.toml")):
        versions = [entry["version"] for entry in tomllib.loads(index.read_text())["version"]
                    if not entry.get("yanked")]
        if not versions:
            continue
        version = max(versions, key=numbers)
        with zipfile.ZipFile(site / "packages" / index.stem / f"{version}.zip") as archive:
            paths = {name.partition("/")[2]: name for name in archive.namelist()}
            yield Package({path: archive.read(name) for path, name in paths.items() if is_needed(path)})


def working_packages():
    for manifest in sorted((TOOL.parent / "packages").glob("*/cxx.toml")):
        files = {path.relative_to(manifest.parent).as_posix(): path
                 for path in [manifest, manifest.parent / "README.md", *manifest.parent.glob("manual/*")]}
        yield Package({name: path.read_bytes() for name, path in files.items()
                       if is_needed(name) and path.exists()})


def pandoc(text, *arguments):
    try:
        result = subprocess.run(["pandoc", *arguments], input=text, capture_output=True, text=True)
    except FileNotFoundError:
        fail("the manuals need the program 'pandoc'; docs/toolchain.md")
    if result.returncode != 0:
        fail(f"pandoc has failed:\n{result.stderr}")
    return result.stdout


def without_html(node):
    """Turns HTML in a document of pandoc into text. Its option `-raw_html` has no effect on `gfm`."""
    if isinstance(node, list):
        return [without_html(item) for item in node]
    if not isinstance(node, dict):
        return node
    if node.get("t") == "RawInline":
        return {"t": "Str", "c": node["c"][1]}
    if node.get("t") == "RawBlock":
        return {"t": "Para", "c": [{"t": "Str", "c": node["c"][1]}]}
    return {key: without_html(value) for key, value in node.items()}


def convert(package, manuals):
    """The contents and the text of a manual in HTML. They contain only what Markdown can say."""
    document = without_html(json.loads(pandoc(package.manual, "-f", "gfm", "-t", "json")))
    page = pandoc(json.dumps(document), "-f", "json", "-t", "html5", "--toc", "--toc-depth=3", "--wrap=preserve",
                  f"--template={PARTS / 'manual.html'}", "-M", "title=manual")

    def link(match):
        attribute, target = match[1], html.unescape(match[2])
        if manual := re.fullmatch(r"\.\./(\w+)/README\.md(#.*)?", target):
            # Not every published version has a manual.
            target = f"../{manual[1]}/index.html{manual[2] or ''}" if manual[1] in manuals else "../../index.html"
        elif attribute == "src" and target in package.files:
            pass
        elif attribute == "src" or not re.match(r"https://|#", target):
            fail(f"the manual of {package.name} must not link to '{target}'")
        return f'{attribute}="{html.escape(target)}"'

    contents, text = re.sub(r'\b(href|src)="([^"]*)"', link, page).split("<!-- text -->\n", 1)
    return contents.strip(), text


def make_page(**values):
    page = (PARTS / "page.html").read_text()
    return re.sub(r"\{\{(\w+)\}\}", lambda match: values[match[1]], page).encode()


def in_groups(packages):
    known = [name for names in GROUPS.values() for name in names]
    groups = {**GROUPS, "Others": sorted(packages.keys() - set(known))}
    for title, names in groups.items():
        if members := [packages[name] for name in names if name in packages]:
            yield title, members


def make_pages(packages):
    """All files, by their paths in the site."""
    manuals = {name for name, package in packages.items() if package.manual}

    def links(root):
        for title, members in in_groups(packages):
            items = "".join(f'<li><a href="{root}manual/{member.name}/index.html">{member.name}</a></li>\n'
                            for member in members if member.name in manuals)
            if items:
                yield f'<h2>{title}</h2>\n<ul class="packages">\n{items}</ul>\n'

    pages = {f"manual/{name}": (PARTS / name).read_bytes() for name in ("style.css", "packages.svg")}
    for name in sorted(manuals):
        package = packages[name]
        contents, text = convert(package, manuals)
        pages[f"manual/{name}/index.html"] = make_page(
            title=f"{name} - cxx packages", description=html.escape(package.description), root="../../",
            version=f"{name} {package.version}", body=text,
            navigation=f'<div class="contents">{contents}</div>\n{"".join(links("../../"))}')
        for path, data in package.files.items():
            if path.startswith("manual/"):
                pages[f"manual/{name}/{path}"] = data

    body = (PARTS / "front.html").read_text()
    for title, members in in_groups(packages):
        rows = ""
        for member in members:
            title_cell = f"<code>{member.name}</code>"
            if member.name in manuals:
                title_cell = f'<a href="manual/{member.name}/index.html">{title_cell}</a>'
            rows += (f"<tr><td>{title_cell}</td><td>{member.version}</td>"
                     f"<td>{html.escape(member.description)}</td></tr>\n")
        body += (f"<h2>{title}</h2>\n<table>\n<tr><th>Package</th><th>Version</th><th>Contents</th></tr>\n"
                 f"{rows}</table>\n")
    pages["index.html"] = make_page(title="Packages for cxx", description="The package repository of cxx",
                                    root="", version="", navigation="".join(links("")), body=body)
    return pages


def main():
    is_preview = sys.argv[1:2] == ["--preview"]
    if len(sys.argv) != 2 + is_preview or sys.argv[-1].startswith("-"):
        sys.exit(__doc__.split("\n\n")[1])
    site = pathlib.Path(sys.argv[-1])
    packages = {package.name: package
                for package in (working_packages() if is_preview else published_packages(site))}
    if not packages:
        fail(f"there are no packages in '{site}'")
    pages = make_pages(packages)
    for path, data in pages.items():
        target = site / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
    # What an older version had.
    for file in (site / "manual").rglob("*"):
        if file.is_file() and file.relative_to(site).as_posix() not in pages:
            file.unlink()
    print(f"{sum(bool(package.manual) for package in packages.values())} manuals of "
          f"{len(packages)} packages in '{site}'")


main()
