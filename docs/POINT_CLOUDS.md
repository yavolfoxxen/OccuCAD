# Point clouds

This document describes the point cloud module: the files that it reads, the commands and the limits. The reasons and the sources are in [the research](research/POINT_CLOUDS.md).

No person has tested the module in a headset. The limits for the Quest 2 are estimates. The [user guide](USER_GUIDE.md#scans) tells you how to use the tools.

## Parts

| Folder | Contents |
|---|---|
| `cloud/src/` | The library in C++. It does not use Godot. |
| `cloud/gdext/` | The node `VrCloud`: commands and display |
| `cloud/tests/` | Tests of the library |
| `cloud/headset_test/` | A small app that measures the speed of the display |
| `app/cloud/` | The scan mode for the headset (`scan_editor.gd`), the shader and the tests |

The module does not change the CAD core. If the library is not in the app, `scan_editor.gd` gives a message, and all other functions operate.

## Files

| Source | Files |
|---|---|
| Scanners and mesh programs | `.ply`, `.pcd`, `.xyz`, `.pts`, `.asc`, `.csv`, `.txt` |
| USGS lidar and other surveys | `.las`, `.laz` (LAS 1.0 to 1.4) |
| COLMAP | `points3D.bin`, `points3D.txt`, `fused.ply` |
| Meshroom | `densePointCloud.usda`, `sfm.usda`, `.abc`, `.sfm`, `.json`, `.ply` |

The module writes `.ply`, `.xyz` and `.pcd`. It does not change the original file. The scan mode writes a new file with `_clean` in its name.

- **Units.** The positions are in millimetres. LAS files contain the unit of the map. PLY files can give a unit in a comment. The module ignores unknown units in comments. If the file has no known unit, the module uses metres if the scan is smaller than 20 units, and millimetres if not. The user can change the unit.
- **Colors in text files.** A header line, for example `//X Y Z R G B Intensity`, gives the columns. Without a header, the module estimates them. A line with 7 numbers has the intensity before the color in a `.pts` file, and after the color in other files.
- **COLMAP and Meshroom** do not know the true size of an object. Use "Set true size": select two points and type their distance.
- **Map coordinates.** The module keeps large coordinates as a 64-bit origin. The saved file has them again. A turn or a change to the true size removes them.
- **Large files.** The module keeps a maximum of 5 million points. From a larger file, it uses one point of 2, 3 or more. It tells the user.
- **One area of a large file.** "Open area" reads the file again and keeps all points in a box. If the box also has more than 5 million points, the module uses one point of 2, 4, 8 or more. For `.las` and `.laz` files, the first load keeps the limits of each part of the file. The module then reads only the parts that touch the box. This is quick if near points are near in the file. A box in a lidar file has no limit for the height. The module cannot open one area of a `.usda` file.
- **USGS noise.** Points that the survey marks as noise are selected after the load, and the message tells the user. The user can delete them immediately. "Smooth" changes only the selected points, and its number pad says so.
- LAZ point formats 4, 5, 9 and 10 contain waveforms. The module cannot read them.

## Commands

`exec(cmd: Dictionary) -> Dictionary` has the same form as in the CAD core: the result has `ok`, and `error` if a command does not work. Lengths are in millimetres.

The commands in the first table are slow. They give `started` and operate on a second thread. The signal `progress(value)` gives 0 to 1. The signal `finished(command, result)` gives the result. During this time, only `cancel` operates. The signals `command_started(name)` and `command_failed(name, error)` are for the log. `pick`, `clip` and `bounds` have no `command_started`.

`mode` is "replace", "add" or "remove". A filter only selects points. Then use `delete`.

| `cmd` | Fields | Result and function |
|---|---|---|
| `load` | `path`, `unit` ("auto", "mm", "cm", "m", "in", "ft", "usft"), `max_points`, `origin` | `count`, `in_file`, `step`, `format`, `unit`, `unit_known` |
| `load.area` | `box` (`AABB`, in the scan), `path`, `max_points` | Reads all points of the open file in the box. It ends as `load`, and `area` is true. The points stay at their positions. With map coordinates, the scan gets a new `origin` in the area. |
| `save` | `path` | Writes the points that are not deleted |
| `mark.clean` | | Small groups and single points, with automatic values |
| `mark.outliers` | `k`, `n`, `mode` | Points that are far from their `k` nearest points. A larger `n` finds fewer points. |
| `mark.small_groups` | `cell`, `min_points`, `mode` | Groups that do not touch the part |
| `mark.plane` | `tolerance`, `mode` | The largest plane, such as a table |
| `select.grow` | `point`, `distance`, `mode` | All points that touch a point |
| `downsample` | `cell` | Keeps one point in each cube |
| `smooth` | `radius` | Moves the points to a smooth surface |
| `fit` | `shape` ("plane", "cylinder", "sphere"), `tolerance`, `point` | `point`, `direction`, `radius`, `length`, `rms`. It uses the selection, or all points. With `point`, it finds the shape that contains this point of the surface. It uses only the points that touch, and ignores the selection. |
| `compare` | `faces` (from `Mesh.get_faces()`), `range` (0: automatic), `threads` (maximum) | Colors each point by its distance to these triangles. `outside`, `inside` (less than 0), `outside_at`, `inside_at`, `usual` (median), `mean`, `range` |
| `surface` | `detail` (grid steps along the longest side, 16 to 512, usually 128), `flat` (true: a flat bottom at the lowest point) | Makes a closed surface through the visible points. `count` (triangles), `points`, `normals`, `colors` and `indices` (for an `ArrayMesh`), `area`, `empty` (the area without points), `volume`, `pieces`, `step` (the size of a grid step). Orange points of the surface are in an area without points. |
| `level` | `point` | Turns the scan. The selected plane, or the plane at `point`, becomes Z = 0. |
| `front` | `point` | Turns the scan around Z. The selected plane, or the plane at `point`, then points to -Y. A horizontal plane gives an error. |
| `test.make` | `count` | An artificial scan for tests. It ends as `load`. |

| `cmd` | Fields | Function |
|---|---|---|
| `cancel` | | Stops the slow command |
| `undo`, `redo` | | The module has its own list of steps |
| `group.begin`, `group.end` | | All changes between them are one step |
| `select.sphere` | `center`, `to`, `radius`, `mode` | Selects the points along a path from `center` to `to` |
| `select.box` | `transform`, `size`, `mode` | Selects the points in a box |
| `select.half` | `point`, `normal`, `mode` | Selects one side of a plane |
| `select.class` | `classes`, `mode` | Selects classes of a lidar file. 2 is the ground. |
| `select.invert`, `select.clear` | | Changes the selection |
| `surface.faces`, `surface.clear` | - | `faces`: three corners for each triangle of the last surface, counterclockwise from outside. `surface.clear` releases its memory. |
| `compare.range`, `compare.off` | `range` | Changes the distance with the full color, or shows the normal colors |
| `delete`, `keep` | | Deletes the selected visible points, or all other visible points. Hidden points do not change. |
| `transform` | `transform` | Moves, turns or scales the scan |
| `unit` | `unit` | Changes the unit of the file, and thus the size |
| `clip` | `on`, `point`, `normal` | Hides one side of a plane. The tools do not change hidden points. The plane moves, turns and changes its size with the scan, also with Undo and Redo. |
| `slice` | `point`, `normal`, `thickness`, `max_points` | Gives the points near a plane |
| `fit.flat` | `points` (2D), `at`, `shape` ("line", "circle", "arc"), `reach` | Finds a shape near `at` in the points of `slice`. It gives `a`, `b` (the ends), `center`, `radius`, `start`, `span` (radians, counterclockwise), `rms` and `used`. |
| `pick` | `from`, `direction`, `angle` | Gives the first point along a ray |
| `bounds`, `classes` | `selected` (only for `bounds`) | Gives the box of the scan or of the selection, or the number of points in each class |

`get_state()` gives `busy`, `command`, `progress`, `path`, `points`, `alive`, `selected`, `can_undo`, `can_redo`, `spacing`, `color`, `has_classes`, `clip`, `clip_point`, `clip_normal`, `format`, `unit`, `unit_known`, `in_file`, `step`, `area`, `note`, `compared`, `range` and `origin`. The signal `changed` tells you to read it again.

The properties `budget` (points on the display) and `point_scale` change the display. `set_brush(center, radius, color)` shows the sphere tool.

`origin` is an Array of three 64-bit numbers in millimetres. The position on the map is `origin` plus the position in the scan. Without `origin`, `load` selects one. The same points in a different sequence can then get a different origin. To open a saved scan at the same position again, give the `origin` and the `unit` from `get_state()`. The points must be near this origin, because positions far from it are not accurate.

## The surface

`cloud/src/surface.cpp` makes a closed surface with the method "Screened Poisson Surface Reconstruction", on a regular grid and with our own code.

1. It uses the mean position of the points in each grid step, and finds the direction of the surface from the 12 nearest positions.
2. It finds the outside. The scanner saw each point from outside, so it sends rays from the two sides of each point. The side with more free rays is the outside. A grid with larger steps corrects the points that are not clear, for example deep in a cup.
3. It solves the Poisson equation with some grids of different size. The result is a number for each grid point: 0 is outside, and -1 is inside.
4. It makes triangles where this number is -0.5. Each edge has exactly two triangles, and the faces do not go through each other.
5. It removes pieces that are very small or that have no points.

In an area without points, the surface continues with a smooth shape. An area has no points if the nearest point is more than 2.5 grid steps away, or 2.5 times the distance between points.

The sculpt library gets the triangles with its command `solid`, and the mesh library with `triangles`. The scan mode makes the surface again with 96 steps for the mesh, because a mesh of 6000 triangles cannot show more.

Time and memory on a PC with 4 threads, for 200 000 points. The two test models (armadillo and bunny) have an error of 0.15 mm in 100 mm:

| Program | Time | Largest memory | Triangles |
|---|---|---|---|
| Our code, 128 steps | 0.4 to 0.5 s | 75 MB for the full program, 53 MB for the grid | 78 000 to 113 000 |
| Our code, 192 steps | 0.9 to 1.1 s | 167 to 191 MB for the grid | 181 000 to 257 000 |
| PoissonRecon 18.76, depth 7 | 1.3 to 1.5 s with the files | 114 to 119 MB | 64 000 to 92 000 |
| PoissonRecon 18.76, depth 8 | 2.7 to 3.6 s with the files | 157 to 180 MB | 263 000 to 372 000 |

PoissonRecon also got the correct normals, and our code found them. The time on a Quest 2 is not measured. We estimate four times more. The grid uses a maximum of 200 MB. If it needs more, the steps become larger.

## Damaged files

A damaged file gives an error, not a crash. `cloud/build.sh` applies two corrections for this from `scripts/patches/`: one for laz-perf and one for Alembic. The tests make random changes in small LAZ files. After a change of a reader, test it with more random changes and with `-fsanitize=address,undefined`.

While the scan mode reads a file, `user://scan.mark` contains its path. If this file exists at the next start, the scan stopped the app. Then the app does not open the scan of the part automatically.

## Known limits

- "Fit to scan" can fail if the radius of a circle or an arc is less than approximately 5 times the distance between points. If an arc continues in a straight line, the ends of the arc can be some degrees too long. The radius is more accurate.
- The display shows 500 000 points at the same time. This number is an estimate. [Issue 37](https://github.com/yavolfoxxen/OccuCAD/issues/37) measures it.
- "Clean" is for scans of objects. In an aerial lidar file it can also select trees. Examine the red points before you delete them.
- "Make surface" needs walls that are thicker than approximately 3 times the distance between points. In a thinner wall, the two sides can become one. A point that is far from the object makes the grid steps too large, so clean the scan first.
- A scan of only one side also gives a closed surface, but its back is only a smooth shape.
- A point that is very far from the scan does not stop the scan tools. "Clean" selects it. "Fewer points" keeps it.
- "Compare with part" uses the triangles of the display. On a round face, they are a small distance from the exact surface. A movement of the scan removes the colors. The saved file has the normal colors. While the colors follow the part, the calculation starts 0.3 seconds after the last change and uses a maximum of 2 threads. It stops for a new change or an open sketch.
- The list of undo steps uses a maximum of 200 MB. Then the module removes the oldest steps.
- The `.vrcad` file contains only the name, the unit and the origin of the scan (`scan.set` in [INTERFACE.md](INTERFACE.md)). The user must copy the scan file too.
- A sketch shows a maximum of 6000 points of the scan. "Sketch on plane" makes a plane exactly parallel to a main plane if the angle is less than 0.5 degrees.
