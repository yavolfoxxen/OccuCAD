# Rules for work in this repository

## Folders

| Folder | Owner | Branch |
|---|---|---|
| `core/`, `gdext/`, `scripts/`, `third_party/`, `app/` (project files) | CAD core and build | `core` |
| `app/vr/` | VR interface | `vr-interface` |
| `app/voice/` | Voice entry | `voice` |
| `docs/research/`, `app/licenses/` | Research | `research` |
| `docs/`, `README.md`, `CHANGELOG.md`, `CONTRIBUTING.md`, `CLAUDE.md`, `scripts/check_docs.py` | Documentation | `claude/project-thread-wdw31l` |

## Branches

1. Start your branch from `main`.
2. Change files only in your own folder.
3. Push to your own branch. Do not push to `main`.
4. Make small commits. Each commit must run.
5. Tell the owner of `core` when a change is ready. This owner does the tests and merges the branch into `main`.
6. Get the new `main` into your branch frequently.

Do not commit binary libraries (`.so`), APK files, keys, passwords or personal data. The repository is public.
Small data files that the app must have, such as a speech model, are permitted. Ask before you add a file larger than 40 MB.

## Documents

1. If your change makes a document incorrect, correct that document in the same commit. You can do this in `docs/` too.
2. Add each change that a user can see to "Not released" in `CHANGELOG.md`.
3. Run `python3 scripts/check_docs.py` before you push. It finds missing commands, tools, files, versions and links. It cannot find an incorrect explanation.
4. If a large change needs new text, tell the documentation owner.

The documentation owner writes the user guide, compares all documents with the code, and can correct documents in each folder.

| Change | Document |
|---|---|
| Command, field or state of the core | `docs/INTERFACE.md` |
| Saved file | `docs/FILE_FORMAT.md` |
| Tool, button or panel | `docs/TOOLS.md`, `app/vr/README.md` and `docs/USER_GUIDE.md` |
| Spoken words or voice functions | `docs/TOOLS.md`, `app/voice/README.md` and `docs/USER_GUIDE.md` |
| Build step or version of a tool | `docs/BUILD.md` |
| Decision or known limit | `docs/DESIGN.md` |
| Library, model, font or icon | `docs/research/SOURCE_PROJECTS.md`, and the "About" text in `docs/research/LICENSE_RULES.md` and `app/vr/help_panel.gd` |

## Text style

Use ASD-STE100 for all text: documents, comments, commit messages and text in the app.

- Use short sentences and the active voice.
- Give one instruction in each sentence.
- Use one word for one meaning.

## Licenses

- Copy code only from projects with a free and open source license that agrees with `docs/research/LICENSE_RULES.md`.
- Add each new source project to `docs/research/SOURCE_PROJECTS.md`.
- Put `SPDX-License-Identifier: LGPL-2.1-or-later` in the first comment of each new source file of OccuCAD. Do not change the notices in files from other projects.
