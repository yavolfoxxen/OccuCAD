#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Finds text that does not obey some rules of ASD-STE100.

Usage: python3 scripts/check_style.py [--count] [files or folders]
Without files, it reads all documents, code comments and texts of the app.
It finds long sentences, contractions and words that are not approved. It does not find all errors.
The exit code is 1 if there is a problem.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
LONGEST = 25
# Files that a different owner changes at this time. Remove a name when its text is correct.
LATER = {"part_editor.gd"}
SKIP = {"third_party", "addons", "android", "build", "licenses", ".git", ".godot", "bin"}
# Word that is not approved: the word to use. A key is a regular expression.
WORDS = {
    r"utili[sz]e[sd]?": "use", r"via": "through, with", r"ensures?": "make sure", r"should": "must, or remove it",
    r"may": "can", r"might": "can", r"allows?|allowed": "let, permit", r"however": "but",
    r"therefore": "thus", r"in order to": "to", r"prior to": "before", r"simply|just|basically|actually": "remove it",
    r"easily": "easy", r"e\.g\.|i\.e\.|etc\.": "for example, that is", r"multiple|several|various": "many, more than one",
    r"additional(ly)?|furthermore|moreover": "more, also", r"fix|fixes": "correct, repair", r"perform(s|ed)?": "do",
    r"achieve[sd]?|obtain(s|ed)?": "get", r"require[sd]?": "must have, is necessary", r"attempt(s|ed)?": "try",
    r"whether": "if", r"upon": "on, after", r"within": "in", r"towards?": "to",
    r"big(ger|gest)?": "large", r"don't|doesn't|can't|isn't|won't|it's|aren't|didn't|you're|that's|wasn't|there's|let's": "write the full words",
    r"robust(ly)?|seamless(ly)?|leverage[sd]?|comprehensive": "remove it",
}
BAD = [(re.compile(r"(?<![\w`.-])(" + k + r")(?![\w`-])", re.I), v) for k, v in WORDS.items()]


def clean(t):
    t = re.sub(r"`[^`]*`", "CODE", t)
    t = re.sub(r"!?\[([^\]]*)\]\([^)]*\)", r"\1", t)
    t = re.sub(r"https?://\S+", "LINK", t)
    t = re.sub(r'"[^"]*"|“[^”]*”', "QUOTE", t)
    return t.replace("**", "")


def sentences(t):
    """Divides a text. As in ASD-STE100, text in parentheses and text after a colon are separate."""
    inner = re.findall(r"\(([^()]*)\)", t)
    return re.split(r"(?<=[.!?:;])\s+", re.sub(r"\([^()]*\)", "", t)) + inner


def markdown(path):
    code = False
    for n, line in enumerate(path.read_text(encoding="utf-8").split("\n"), 1):
        if line.startswith(("```", "~~~")):
            code = not code
        elif not code and not line.startswith((">", "    ")):
            for cell in clean(line).split("|"):
                yield n, cell


def comments(path):
    """Gives each block of comment lines as one text."""
    mark = "#" if path.suffix in (".gd", ".py", ".sh") else "//"
    start, text = 0, []
    for n, line in enumerate(path.read_text(encoding="utf-8", errors="replace").split("\n") + [""], 1):
        s = line.strip()
        if s.startswith(mark) and not s.startswith("#!"):
            start = start or n
            text.append(s.lstrip("#/! "))
            continue
        if text:
            yield start, clean(" ".join(text))
            start, text = 0, []
        m = re.search(r"\s" + re.escape(mark) + r"+ (.+)$", re.sub(r'"(\\.|[^"\\])*"', lambda q: "Q" * len(q.group()), line))
        if m:
            yield n, clean(m.group(1))


def texts(path):
    """Gives the texts of the app: strings with two words or more."""
    for n, line in enumerate(path.read_text(encoding="utf-8", errors="replace").split("\n"), 1):
        if line.strip().startswith(("#", "//")):
            continue
        for s in re.findall(r'"((?:\\.|[^"\\])*)"', line):
            if re.match(r"[A-Z][a-z]* \w", s) and s.rstrip().endswith((".", "!", "?")):
                yield n, s.replace('\\"', "'").replace("\\n", " ")


def problems(path):
    parts = [markdown(path)] if path.suffix == ".md" else [comments(path)] + ([texts(path)] if path.suffix in (".gd", ".cpp", ".h") and "test" not in str(path) else [])
    for part in parts:
        for n, text in part:
            for s in sentences(text):
                c = len(re.findall(r"[\w%°/.'’+-]*\w[\w%°/.'’+-]*", s))
                if c > LONGEST and s.count("CODE") < 4:   # A list of names is not a sentence.
                    yield n, f"{c} words in one sentence: {s.strip()[:70]}"
            for rule, use in BAD:
                for m in rule.finditer(text):
                    yield n, f'"{m.group(1)}": {use}'


def files(args):
    roots = [pathlib.Path(a).resolve() for a in args] or [ROOT]
    for r in roots:
        for p in [r] if r.is_file() else sorted(r.rglob("*")):
            if p.suffix in (".md", ".gd", ".cpp", ".h", ".py", ".sh") and not SKIP & set(p.parts) and p.name not in LATER | {"check_style.py"}:
                yield p


if __name__ == "__main__":
    args = [a for a in sys.argv[1:] if a != "--count"]
    total = 0
    for p in files(args):
        found = list(problems(p))
        total += len(found)
        name = p.relative_to(ROOT) if ROOT in p.parents else p
        if "--count" in sys.argv:
            if found:
                print(len(found), name)
        else:
            for n, text in found:
                print(f"{name}:{n}: {text}")
    print(f"{total} problems of style")
    sys.exit(1 if total else 0)
