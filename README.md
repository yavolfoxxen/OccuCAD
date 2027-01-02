<img src="app/icon.svg" width="128" alt="OccuCAD icon: an octopus in a gear, with four soft arms and four mechanical arms">

# OccuCAD

OccuCAD is a parametric CAD app for the Meta Quest 2. It runs on the headset. A PC is not necessary.

You draw sketches in 3D space, add constraints and named variables, and make solid parts.

**Status:** version 0.30.0 has sketches, solids, sculptures of digital clay, mesh editing, voice entry, measurements, scans, and import and export of files (STEP, IGES, BREP, STL, 3MF, OBJ, PLY and DXF; GLB only for export; SVG only for import). The automatic tests pass on a PC. No headset test is complete.

## Contents

| Document | Contents |
|---|---|
| [docs/USER_GUIDE.md](docs/USER_GUIDE.md) | How to use the app |
| [docs/TOOLS.md](docs/TOOLS.md) | List of all tools and features: what they do and how to start them |
| [CHANGELOG.md](CHANGELOG.md) | Changes in each version |
| [docs/INTERFACE.md](docs/INTERFACE.md) | Commands and data of the CAD core |
| [docs/POINT_CLOUDS.md](docs/POINT_CLOUDS.md) | Files and commands of the point cloud module |
| [docs/SCULPTING.md](docs/SCULPTING.md) | Commands of the sculpt module, and the final combination of clay and solids |
| [docs/PHOTOS.md](docs/PHOTOS.md) | Commands and limits of the measures in photos |
| [docs/NETWORK.md](docs/NETWORK.md) | Commands and limits of the files from the network |
| [docs/STRENGTH.md](docs/STRENGTH.md) | Commands and limits of the strength calculation |
| [docs/MESH_EDITING.md](docs/MESH_EDITING.md) | Commands and limits of the mesh tools |
| [app/vr/README.md](app/vr/README.md) | Controls and the VR interface |
| [app/voice/README.md](app/voice/README.md) | Voice entry |
| [diagnostics/README.md](diagnostics/README.md) | Diagnostics app for a Linux PC: get logs and measurements from the headset |
| [docs/FILE_FORMAT.md](docs/FILE_FORMAT.md) | Format of the saved files |
| [docs/BUILD.md](docs/BUILD.md) | How to build the app |
| [docs/DESIGN.md](docs/DESIGN.md) | How the app works, and the reasons for the decisions |
| [docs/research/SOURCE_PROJECTS.md](docs/research/SOURCE_PROJECTS.md) | Source projects and their licenses |
| [docs/research/LICENSE_RULES.md](docs/research/LICENSE_RULES.md) | License rules, and the steps before a release |
| [docs/research/FEATURE_IDEAS.md](docs/research/FEATURE_IDEAS.md) | Feature list, in order of value |
| [CONTRIBUTING.md](CONTRIBUTING.md) | Folders, branches and text style |

## Planned work

The [issues](https://github.com/yavolfoxxen/OccuCAD/issues) show the planned features and the known bugs. The label `next` shows what comes first.

## Source projects

OccuCAD uses the planegcs solver from [FreeCAD](https://github.com/FreeCAD/FreeCAD) and [Open CASCADE Technology](https://github.com/Open-Cascade-SAS/OCCT). The GNU LGPL 2.1 applies to them. It also uses the [Godot Engine](https://godotengine.org) (MIT). The full list is in [SOURCE_PROJECTS.md](docs/research/SOURCE_PROJECTS.md).

## License

The license of OccuCAD is LGPL-2.1-or-later. See [LICENSE](LICENSE).
