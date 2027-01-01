# Instructions for Claude

- Read `CONTRIBUTING.md` first: folders, branches, issues, and which documents to change.
- Do not read a long document in full. `python3 scripts/section.py docs/INTERFACE.md` lists the headings. Add a word to see that section.

| Before you | Read |
|---|---|
| call the CAD core or change it | The related sections of `docs/INTERFACE.md` |
| change a method of the core | The related section of `docs/DESIGN.md` (reasons and known limits) |
| build or test | `docs/BUILD.md` |
| change the interface | `app/vr/README.md` |

- In `CHANGELOG.md`, only "Not released" at the top is necessary.
- Use ASD-STE100 for all text. Keep it short: facts that a reader must know, no history, each fact in one place.
- Run `python3 scripts/check_docs.py` before you push. It also runs `scripts/check_style.py`.
- The repository is public. Do not write personal data in it.
