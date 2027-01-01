#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Shows one section of a document, so that you do not read the full file.

Usage: python3 scripts/section.py docs/INTERFACE.md            lists the headings and their sizes
       python3 scripts/section.py docs/INTERFACE.md threads    shows the sections with this word in the heading
"""
import pathlib
import re
import sys

if len(sys.argv) < 2:
    sys.exit(__doc__)
code, parts = False, [["", []]]
for line in pathlib.Path(sys.argv[1]).read_text(encoding="utf-8").split("\n"):
    code ^= line.startswith("```")
    if not code and re.match(r"#+ ", line):
        parts.append([line, []])
    else:
        parts[-1][1].append(line)
word = " ".join(sys.argv[2:]).lower()
found = [p for p in parts if p[0] and word in p[0].lower()]
for head, text in found:
    print(head + "\n" + "\n".join(text) if word else f"{len(' '.join(text).split()):5} words  {head}")
if not found:
    sys.exit("No heading has this text. Run the script without it to see all headings.")
