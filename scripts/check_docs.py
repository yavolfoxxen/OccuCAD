#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Finds documentation that does not agree with the code.

Usage: python3 scripts/check_docs.py
It needs no build. The exit code is 1 if there is a problem.
"""
import ast
import pathlib
import re
import sys

import check_style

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
core = "".join(read(f"core/src/{f}") for f in ("session_util.h", "session.cpp", "cmd_sketch.cpp", "cmd_feature.cpp", "state.cpp"))   # The sequence is important for block().
main = block(core, "json Session::dispatch(", "json Session::sketchCmd(")
sketch = block(core, "json Session::sketchCmd(", "void Session::checkFeature(")
feature = block(core, "json Session::featureCmd(", "json Session::state(")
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


# List of tools: the way on the wheel and the spoken words of each tool
def leaves(items, way=()):
    for item in items:
        if item == "":   # An empty place on the wheel
            continue
        if isinstance(item, str):
            yield item, " > ".join(way + (labels[item],))
        else:
            yield from leaves(item[2], way + (item[0],))


spoken = dict(re.findall(r'"([^"]+)": "(\w+)"', block(actions, "const SPOKEN", "## Words that")))
tools = read("docs/TOOLS.md")
for name, start, end, other in (("WHEEL_SKETCH", "## Tools in a sketch", "## Tools in the part", "3d"),
                                ("WHEEL_PART", "## Tools in the part", "## Controls and functions", "2d")):
    words = {v.lower().replace("3-", "three "): k for k, v in labels.items() if not k.endswith(other)}
    words.update(spoken)
    # These words are different in a sketch and in the part. See phrases() in actions.gd.
    words["box"] = words["make a box"] = "rect" if other == "3d" else "box"
    for w in ("rotational symmetry", "circular pattern", "round pattern", "pattern"):
        words[w] = "polar2d" if other == "3d" else "polar3d"
    if other == "3d":
        words.update(re.findall(r'"([^"]+)": "(\w+)"', block(actions, "const IN_SKETCH", "}")))
    want = {}
    for tool, way in leaves(ast.literal_eval(block(actions, f"const {name} := ", "\n]")[len(f"const {name} := "):] + "]")):
        want.setdefault(tool, set()).add(way)
    rows = {}
    for row in re.findall(r"^\| (.+) \|$", block(tools, start, end), re.M):
        cells = row.split(" | ")
        if len(cells) == 5 and cells[0] != "Tool":
            rows[cells[0]] = (set(cells[3].split(" or ")), set(re.findall(r'"([^"]+)"', cells[4])))
    for tool, ways in want.items():
        found = rows.pop(labels[tool], None)
        if found is None:
            problems.append(f"docs/TOOLS.md: the tool \"{labels[tool]}\" is missing ({start[3:]})")
            continue
        if found[0] != ways:
            problems.append(f"docs/TOOLS.md: the way to \"{labels[tool]}\" on the wheel is {' or '.join(sorted(ways))}")
        say = {w for w, k in words.items() if k == tool}
        if found[1] != say:
            problems.append(f"docs/TOOLS.md: the words for \"{labels[tool]}\" are {', '.join(sorted(say))}")
    problems += [f"docs/TOOLS.md: the tool \"{t}\" is not on the wheel ({start[3:]})" for t in rows]

# Tools and commands of the scans, the sculptures and the meshes
for name, file, wheel in (("scan", "app/cloud/scan_editor.gd", "WHEEL_SCAN"), ("sculpture", "app/sculpt/sculpt_editor.gd", "WHEEL"),
                          ("mesh", "app/mesh/mesh_editor.gd", "WHEEL")):
    scan = read(file)
    labels = dict(re.findall(r'^\t"(\w+)": \{"label": "([^"]+)"', scan, re.M))
    words = {v.lower(): k for k, v in labels.items()}
    words.update(re.findall(r'"([^"]+)": "(\w+)"', block(scan, "const SPOKEN", "}")))
    rows = {c[0]: c for c in (r.split(" | ") for r in re.findall(r"^\| (.+) \|$", tools[tools.index(f"## Tools for a {name}"):].split("\n## ")[0], re.M))}
    for tool, way in leaves(ast.literal_eval(block(scan, "const " + wheel + " := ", "\n]")[len("const " + wheel + " := "):] + "]")):
        row = rows.get(labels[tool])
        if row is None:
            problems.append(f"docs/TOOLS.md: the {name} tool \"{labels[tool]}\" is missing")
            continue
        if row[2] != way:
            problems.append(f"docs/TOOLS.md: the way to the {name} tool \"{labels[tool]}\" on the wheel is {way}")
        say = {w for w, k in words.items() if k == tool}
        if set(re.findall(r'"([^"]+)"', row[3])) != say:
            problems.append(f"docs/TOOLS.md: the words for the {name} tool \"{labels[tool]}\" are {', '.join(sorted(say))}")
need(re.findall(r'\bcmd == "([\w.]+)"', read("cloud/gdext/cloud_node.cpp")), "docs/POINT_CLOUDS.md", "command")
need(re.findall(r'\bcmd == "([\w.]+)"', read("sculpt/gdext/clay_node.cpp")), "docs/SCULPTING.md", "command")
need(re.findall(r'\bcmd == "([\w.]+)"', read("photo/gdext/photo_node.cpp")), "docs/PHOTOS.md", "command")
need(re.findall(r'\bcmd == "([\w.]+)"', read("net/gdext/net_node.cpp")), "docs/NETWORK.md", "command")
need(re.findall(r'\bcmd == "([\w.]+)"', read("strength/gdext/strength_node.cpp")), "docs/STRENGTH.md", "command")
need(re.findall(r'\bcmd == "([\w.]+)"', read("mesh/gdext/mesh_node.cpp")), "docs/MESH_EDITING.md", "command")

# The advice for the errors of the core
source = "".join(p.read_text(encoding="utf-8") for p in sorted((ROOT / "core/src").glob("*.[ch]*")))
for text in re.findall(r'^\t"((?:[^"\\]|\\.)+)": "', read("app/vr/advice.gd"), re.M):
    if text not in source:
        problems.append(f"app/vr/advice.gd: the core has no error \"{text}\"")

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
for p in docs + [q for d in ("app", "core", "gdext", "scripts") for e in ("*.gd", "*.cpp", "*.h", "*.py", "*.sh") for q in (ROOT / d).rglob(e)]:
    if re.search(r"^(<<<<<<<|>>>>>>>) ", p.read_text(encoding="utf-8", errors="replace"), re.M):
        problems.append(f"{p.relative_to(ROOT)}: git conflict marks")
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

# Style of all text
problems += [f"{p.relative_to(ROOT)}:{n}: {t}" for p in check_style.files([]) for n, t in check_style.problems(p)]

for t in problems:
    print(t)
print(f"{len(problems)} problems in {len(docs)} documents")
sys.exit(1 if problems else 0)
