#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Finds documentation that does not agree with the code.

Usage: python3 scripts/check_docs.py
It needs no build. The exit code is 1 if there is a problem.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
problems = []


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def block(text, start, end):
    """Gives the text from start to end. A missing start is a problem of this script, not of the documents."""
    i = text.find(start)
    j = text.find(end, i + len(start))
    if i < 0 or j < 0:
        sys.exit(f"check_docs.py cannot find the code: {start}. Correct this script.")
    return text[i:j]


def need(names, doc, what):
    if not names:
        sys.exit(f"check_docs.py found no {what} in the code. Correct this script.")
    text = read(doc)
    for n in sorted(set(names)):
        if f"`{n}`" not in text and f"`{n}(" not in text:
            problems.append(f"{doc}: the {what} `{n}` is missing")


# Commands, feature types, constraints and shapes of the core
core = read("core/src/session.cpp")
main = block(core, "json Session::dispatch(", "json Session::sketchCmd(")
sketch = block(core, "json Session::sketchCmd(", "void Session::checkFeature(")
feature = block(core, "json Session::featureCmd(", "json Session::state()")
commands = re.findall(r'cmd == "([\w.]+)"', block(core, "json Session::exec(", "json Session::dispatch(") + main)
commands += ["sketch." + c for c in re.findall(r'\bop == "(\w+)"', sketch)]
commands += ["feature." + c for c in re.findall(r'\bop == "(\w+)"', feature)]
interface = "docs/INTERFACE.md"
need(commands, interface, "command")
need(re.findall(r'\{"(\w+)", "', block(core, "kNames = {", "};")), interface, "feature type")
constraints = re.findall(r'"(\w+)"', block(core, "kCon[] = {", "};"))
need(constraints, interface, "constraint")
need(constraints, "docs/FILE_FORMAT.md", "constraint")
need(re.findall(r'\bkind == "(\w+)"', sketch), interface, "shape")
need(re.findall(r'D_METHOD\("(\w+)"', read("gdext/vrcad_node.cpp")), interface, "function")

# Tools of the wheels
actions = read("app/vr/actions.gd")
labels = dict(re.findall(r'^\t"(\w+)": \{"label": "([^"]+)"', actions, re.M))
wheels = block(actions, "const WHEEL_SKETCH", "static func label")
guide = read("docs/USER_GUIDE.md")
for name in sorted({labels[i] for i in re.findall(r'"(\w+)"', wheels) if i in labels}):
    if not re.search(r"\b" + re.escape(name) + r"\b", guide):
        problems.append(f"docs/USER_GUIDE.md: the tool \"{name}\" is missing")

# Files of the VR interface
vr = read("app/vr/README.md")
for f in sorted((ROOT / "app/vr").glob("*.gd")):
    if f"`{f.name}`" not in vr:
        problems.append(f"app/vr/README.md: the file `{f.name}` is missing")

# Version
version = re.search(r'config/version="([^"]+)"', read("app/project.godot")).group(1)
if f'version/name="{version}"' not in read("app/export_presets.cfg"):
    problems.append(f"app/export_presets.cfg: the version is not {version}")
for doc, text in (("README.md", f"version {version}"), ("CHANGELOG.md", f"## {version} "), ("docs/USER_GUIDE.md", f"OccuCAD {version}")):
    if text not in read(doc):
        problems.append(f"{doc}: the version {version} is missing")


# Links between documents
def anchors(path):
    heads = re.findall(r"^#+ (.+)$", path.read_text(encoding="utf-8"), re.M)
    return {re.sub(r"[^\w\- ]", "", h.lower()).replace(" ", "-") for h in heads}


docs = [p for p in ROOT.rglob("*.md") if not {"third_party", "addons", "android", "build"} & set(p.relative_to(ROOT).parts)]
for p in docs:
    # An empty line in a table makes two tables. The second one has no header, so it is not a table.
    lines = p.read_text(encoding="utf-8").split("\n")
    for i, line in enumerate(lines):
        if line.startswith("|") and (i == 0 or not lines[i - 1].startswith("|")) and not lines[i + 1].startswith("|--"):
            problems.append(f"{p.relative_to(ROOT)}:{i + 1}: the table has no header")
    for link in re.findall(r"\]\(([^)\s]+)\)", p.read_text(encoding="utf-8")):
        if re.match(r"\w+:", link):
            continue
        name, _, anchor = link.partition("#")
        target = (p.parent / name).resolve() if name else p
        if not target.exists():
            problems.append(f"{p.relative_to(ROOT)}: the link {link} has no target")
        elif anchor and target.suffix == ".md" and anchor not in anchors(target):
            problems.append(f"{p.relative_to(ROOT)}: the link {link} has no heading")

for t in problems:
    print(t)
print(f"{len(problems)} problems in {len(docs)} documents")
sys.exit(1 if problems else 0)
