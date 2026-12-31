# Rules for work in this repository

## Folders

| Folder | Owner | Branch |
|---|---|---|
| `core/`, `gdext/`, `scripts/`, `third_party/`, `docs/`, `app/` (project files) | CAD core and build | `core` |
| `app/vr/` | VR interface | `vr-interface` |
| `app/voice/` | Voice entry | `voice` |
| `docs/research/`, `app/licenses/` | Research | `research` |

## Branches

1. Start your branch from `main`.
2. Change files only in your own folder.
3. Push to your own branch. Do not push to `main`.
4. Make small commits. Each commit must run.
5. Tell the owner of `core` when a change is ready. This owner does the tests and merges the branch into `main`.
6. Get the new `main` into your branch frequently.

Do not commit binary libraries (`.so`), APK files, keys, passwords or personal data. The repository is public.
Small data files that the app must have, such as a speech model, are permitted. Ask before you add a file larger than 40 MB.

## Text style

Use ASD-STE100 for all text: documents, comments, commit messages and text in the app.

- Use short sentences and the active voice.
- Give one instruction in each sentence.
- Use one word for one meaning.

## Licenses

- Copy code only from projects with a free and open source license that agrees with `docs/research/LICENSE_RULES.md`.
- Add each new source project to `docs/research/SOURCE_PROJECTS.md`.
- Put `SPDX-License-Identifier: LGPL-2.1-or-later` in the first comment of each new source file of OccuCAD. Do not change the notices in files from other projects.
