# Mesh editing

This document describes the mesh library and its node: direct changes of points, edges and faces. The reasons are in [DESIGN.md](DESIGN.md#meshes).

No person has tested the mesh tools in a headset. The distances and the speed for the Quest 2 are estimates. The [user guide](USER_GUIDE.md#meshes) tells you how to use the tools.

## Parts

| Folder | Contents |
|---|---|
| `mesh/src/` | The library in C++. It does not use Godot or OpenCASCADE. `basic.cpp` has the shapes, the checks, the triangles and the smooth surface, `select.cpp` the selection and the movement, `tools.cpp` the tools, and `more.cpp` the slide, the knife, the circle and more types of selection. |
| `mesh/gdext/` | The node `VrMesh`: commands and display. It is in the same file as `VrCad`. |
| `mesh/tests/` | Tests of the library. `mesh_tests 500 1` does 500 random tests from number 1, and measures the speed. |
| `core/src/cage.cpp` | The feature `mesh` of the CAD core: it makes a solid from the mesh |
| `app/mesh/` | The mesh mode for the headset (`mesh_editor.gd`), the shader of the lines and the tests |

## The mesh

A mesh has points, faces and sharp edges. A face is a list of three or more point numbers, counterclockwise when you look at it from the outside. An edge has no data of its own: it is a pair of two point numbers in a face. [INTERFACE.md](INTERFACE.md#feature-commands) has the format in "Meshes".

`VrMesh` has a copy of the mesh and the selection. After each change, `mesh_editor.gd` sends the mesh to the core with `feature.edit`. Thus one change is one undo step of the part. After undo, `mesh_id` in the state of the core is different, and the mode reads the mesh again with `mesh.get`.

## Commands

`exec(cmd: Dictionary) -> Dictionary` does the command immediately. The result has `ok`, and `error` if the command did not work. A command with an error changes nothing. Positions and lengths are in millimetres. `kind` is `point`, `edge` or `face`. An edge is a `Vector2i` with two point numbers.

The signals `command_started(name)` and `command_failed(name, error)` are for the log. Commands that come in each frame or only read the mesh (`pick`, `selection`, `get`, `move.to`, `loop.lines`, `bevel.most`, `circle.radius`, `select.sphere`) have no `command_started`.

All commands that change the mesh use the selection, and then select their result. With `mirror` (0: X, 1: Y, 2: Z), they also change the other side of the plane through 0.

### Data and selection

| `cmd` | Fields | Function and result |
|---|---|---|
| `get` | | The mesh: `points`, `sizes`, `corners`, `sharp` |
| `set` | `mesh` | Replaces the mesh. The selection stays if the faces are the same. |
| `keep`, `back` | | Keeps the mesh and the selection, and brings them back. The preview of a tool uses them. |
| `shape` | `shape` ("box", "cylinder", "cone", "ball", "torus"), `size`, `height`, `depth`, `parts`, `at`, `join` | A simple shape. `parts` is the number of divisions. With `join`, it is added to the mesh. |
| `triangles` | `triangles` (three corners for each one), `weld`, `join` ("flat", "quads" or ""), `most` | Makes a mesh from triangles, for example from `VrCad.face_triangles()`. The corners go counterclockwise when you look from the outside. `Mesh.get_faces()` of Godot has the opposite sequence. `flat` joins the triangles of each flat area. `most` is the largest number of triangles. |
| `kind` | `kind` | Changes the type of the selection. The selection becomes the elements of the new type. |
| `pick` | `kind`, `from`, `direction`, `angle` | The element at the pointer: `item`, `edge`, `at`, `distance`, `position` (0 to 1 on an edge), `points`, `normal`, `selected`. Without `item`, there is no element. |
| `select` | `item` or `edge`, `mode` ("toggle", "add", "remove", "replace") | `count` |
| `select.sphere` | `center`, `radius`, `mode` ("add", "remove") | Selects all elements that the ball touches |
| `select.clear`, `select.all`, `select.invert` | | |
| `select.grow`, `select.shrink`, `select.linked` | | The adjacent elements, or all connected elements |
| `select.loop`, `select.ring` | | From the selected edges. `select.loop` also operates with two adjacent points or faces. |
| `select.loop` | `item` or `edge`, `from`, `direction`, `mode` ("add", "remove") | The loop through this element. At a point or a face, the ray selects the edge that gives the direction. |
| `select.path` | | Adds the shortest path between the last two elements that `select` added |
| `select.flat` | `angle` (5 degrees) | The connected faces that have the direction of a selected face |
| `select.corners` | `angle` (30 degrees) | All edges with a larger angle between their faces |
| `select.border` | | The edges around the selected faces |
| `select.open` | | Selects the open edges. `count` |
| `selection` | | `middle`, `normal`, `box`, `length` (of one edge), `items` (of points), `sharp` (of edges) |

### Movement

| `cmd` | Fields | Function and result |
|---|---|---|
| `move.begin` | `radius`, `mirror`, `grab` | Starts a movement of the selection. With `radius`, the near points also move, but less. `grab` is a point on the side that the user holds. |
| `move.to` | `transform`, or `distance` | The movement from the start. `distance` moves each point along its own normal. |
| `move.end`, `move.cancel` | | Keeps the new positions, or the old ones |

### Tools

| `cmd` | Fields | Function and result |
|---|---|---|
| `extrude`, `inset` | `distance`, `each` | `each`: each face separately |
| `bevel` | `distance` | |
| `bevel.most` | | `value`: the largest distance that is possible |
| `loop` | `edge`, `cuts`, `position` | New edges around the mesh. `position` is from 0 to 1, only for one cut. |
| `loop.lines` | `edge`, `cuts`, `position` | `lines`: the preview of `loop` |
| `slide` | `grab`, `to`, `part` | Moves points along their edges, or a line of edges to one of its two sides. `grab` is the position of the hand at the start, and `to` its movement. `part` (0 to 1) replaces the length of `to`. `value`: the part, negative on the second side. The maximum is 0.98. |
| `knife` | `from`, and `item` or `edge` and `position` | A cut from the point `from` to a point or an edge of the same face. Without `from`, or with -1, it only adds the point. `point`: the number for the next `from`. `changed` |
| `circle` | `radius` | Puts each closed line of points on a circle |
| `circle.radius` | | `value`: the mean radius of the selection |
| `poke` | | A point in the middle of each face |
| `split.triangles` | | Divides the selected faces, or all, into triangles |
| `cut` | `point`, `normal` | New edges where the plane goes through the mesh |
| `connect`, `divide`, `delete`, `dissolve`, `merge`, `bridge`, `flip`, `flatten`, `duplicate` | | See the [list of tools](TOOLS.md#tools-for-a-mesh) |
| `add.point` | `at`, or `edge` and `position` | A free point, or a point on an edge |
| `fill` | `view` | A face from the selection. `view` is the direction to the user: the face points to it. |
| `close` | | Closes all holes. `count` |
| `weld` | `distance` | Joins near points. `count` is the number of points that are gone. |
| `outward` | | Turns all faces to the outside |
| `relax` | `strength` (0 to 1) | |
| `symmetry` | `axis`, `positive` | Makes one side from the other side. `positive` is the side that stays. |
| `sharp` | `on` | The selected edges stay sharp in the smooth surface, or not |
| `join.flat`, `join.quads` | `angle` | Joins faces on one plane, or pairs of triangles |
| `reduce` | `most` | Decreases the number of triangles |
| `smooth` | `levels` (1 or 2) | Changes the mesh to its smooth surface. The app does not use it: the field `smooth` of the feature keeps the simple mesh. |

`get_state()` gives `kind`, `selected`, `points`, `faces`, `triangles`, `moving`, `sharp`, `box`, and the checks: `open` (edges with one face), `crowded` (edges with more than two faces), `turned` (faces with opposite sides), `loose` (points without a face), `crossing` (faces go through each other) and `closed`.

`faces_mesh()`, `lines_mesh()` and `points_mesh()` give the display. `app/mesh/lines.gdshader` gives the lines and the points the same width at each distance.

## Limits

- A solid can have 20 000 triangles. `smooth` increases the number: level 1 of a box has 48 triangles, and level 3 has 768.
- A copy of a solid has a maximum of 6000 triangles.
- A mesh in the editor can have 100 000 points.
- A mesh has flat faces. If you change a solid into a mesh, its round faces become many flat faces.
- The core refuses a mesh with open edges, with edges that have more than two faces, or with faces that are turned over. It keeps the data and shows the error.

## Speed

We measured these times on a PC. A Quest 2 is possibly four times slower.

| Operation | Time |
|---|---|
| Extrude in a mesh with 4704 faces | 4.6 ms |
| Movement with a soft radius, 4704 faces | 0.8 ms for each frame |
| Smooth surface, 4704 faces, one level | 4.9 ms |
| Check for faces that go through each other, 4704 faces | 8 ms |
| Decrease from 43 200 triangles | 102 ms |
| Solid in the core, 768 triangles | 0.08 s |
| Solid in the core, 3072 triangles | 0.3 s |
| Solid in the core, 19 200 triangles | 2.3 s |

The core makes the solid in its worker thread. The mesh mode shows the mesh immediately and does not wait for the solid.
