# Sculptures

This document describes the sculpt module: digital clay for organic shapes, and the final combination of clay and solids. The reasons are in [DESIGN.md](DESIGN.md#digital-clay).

No person has tested the module in a headset. The limits for the Quest 2 are estimates. The [user guide](USER_GUIDE.md#sculptures) tells you how to use the tools.

## Parts

| Folder | Contents |
|---|---|
| `sculpt/src/` | The library in C++. It does not use Godot. `clay.cpp` has the brushes and undo, `full.cpp` the functions for the full clay, `mesh.cpp` the surface, and `combine.cpp` the final combination. |
| `sculpt/gdext/` | The node `VrClay`: commands and display |
| `sculpt/tests/` | Tests of the library. `clay_tests bench` measures the speed. |
| `app/sculpt/` | The sculpt mode for the headset (`sculpt_editor.gd`), the shader and the tests |

The CAD core keeps the data of each sculpture in the part, but it does not read the data. If the library is not in the app, `sculpt_editor.gd` gives a message, and all other functions operate.

## The clay

The clay is a grid. Each point of the grid has the distance to the surface: negative in the clay, positive in the air. The library keeps only the values near the surface, in blocks of 16 x 16 x 16 points. `step` is the distance between two points of the grid, in millimetres. Thus the smallest detail is approximately two steps.

Each stroke is one undo step. It keeps only the blocks that changed.

## Commands

`exec(cmd: Dictionary) -> Dictionary` puts a command in a list, and one thread for each node does the commands in sequence. Thus the display does not wait. The signal `finished(command, result)` gives the result: `ok`, and `error` if the command did not work. `wait()` stops until the list is empty. Positions and lengths are in millimetres, in the space of the node.

| `cmd` | Fields | Function and result |
|---|---|---|
| `clear` | `step` | New, empty clay |
| `ball` | `center`, `radius` | Adds a ball. This is not an undo step. |
| `stroke.begin` | `tool` ("clay", "smooth", "inflate", "move", "flatten", "crease", "pinch", "twist"), `tip` ("ball", "cube", "cylinder"), `reverse`, `mirror`, `mirror_x` | Starts a stroke. `mirror` also does each change on the other side of the plane X = `mirror_x`. |
| `stroke.move` | `pose` (`Transform3D`), `radius`, `strength` (pressure from 0 to 1, multiplied by the time in seconds) | The next position of the brush. This command has no signal. |
| `stroke.end` | | Ends the stroke |
| `solid` | `faces` (from `Mesh.get_faces()`), `how` ("add", "cut", "common"), `gap` | Adds a closed mesh, removes it, or keeps only the common volume. `gap` makes the mesh larger, up to 4 steps. |
| `cut` | `point`, `normal` | Removes the clay on the side of the normal |
| `smooth` | `times` | Makes all of the clay smooth |
| `resolution` | `step` | Changes the size of the grid |
| `place` | `transform` | Moves, turns and scales the clay. The scale is the same in all directions. |
| `loose` | | Keeps only the largest piece. `count` is the number of pieces that it removed. |
| `data` | | `data`: the clay as text for the part file. `version`: see `get_state()`. |
| `load` | `data` | Reads this text again |
| `write` | `path`, `most` | Writes a PLY file with triangles. `most` is the largest number of triangles. If it is necessary, the file gets a lower resolution. |
| `mesh` | `most` | Gives the surface as `points` (each point one time), `sizes` (the number of corners of each face, always 3) and `corners` (the point numbers, counterclockwise from outside) |
| `combine` | `parts` (Array of `id`, `path`, `solid`, `how`), `folder`, `show` | The final combination, see below |
| `undo`, `redo` | | The clay has its own list of steps |
| `cancel` | | Stops the slow command. The clay is then as before. |

`get_state()` gives `busy`, `waiting`, `command`, `progress` (0 to 1), `can_undo`, `can_redo`, `empty`, `step`, `triangles`, `touch` (the distance from the brush to the surface, negative if the brush touches the clay), `version` (it goes up with each change) and `box`.

## The final combination

Solids, meshes and sculptures stay separate objects in the part. The app combines them only for an export and for "Final part". The objects do not change.

1. The core writes the triangles of each solid to a PLY file. Each sculpture writes its triangles in the full resolution.
2. `combine` reads these files. The sequence is the sequence of the sculptures in the part. `how` is the function of a sculpture:

   | `how` | Name in the app | Function |
   |---|---|---|
   | `add` | Join | Makes one object from the clay and all objects that it touches |
   | `cut` | Cut | Removes the clay from all objects that it touches |
   | `common` | Intersect | Keeps only the common volume of each object that it touches and the clay |
   | (empty) | Separate | The sculpture stays a separate object |

3. The result has `objects` and `unused`. Each object has `parts` (the ids), `changed`, `triangles`, `path` (only if it changed) and `mesh` (only with `show`). `unused` has the sculptures that must cut or intersect, but touch no solid.
4. The core writes the export file. For an object that did not change, it uses the exact solid.

The combination uses the triangles, not the grid of the clay. Thus the corners, edges and flat faces of a solid stay as exact as in an export without clay. Only the surface of the clay has the resolution of the clay.

STEP, IGES and BREP files contain exact surfaces, so they cannot contain clay. For these files, use "Make solid from clay". It makes a solid with a maximum of 4000 flat faces from a copy of the clay.

If a sculpture is a copy of a solid, it replaces this solid in the final part. If you hide the sculpture, the solid comes back.

## Speed and limits

We measured these times on a PC with one thread. A Quest 2 is possibly four times slower.

| Operation | Time |
|---|---|
| One brush movement, 147 000 triangles, brush radius 10 steps | 0.4 to 1.8 ms |
| One brush movement, 147 000 triangles, brush radius 20 steps | 2 to 8.5 ms |
| One brush movement, 377 000 triangles, brush radius 32 steps | 7 to 28 ms |
| Finer clay | 0.8 to 2.2 s |
| Combination of a box and clay with 377 000 triangles | 3.6 s |

- The app does not make the clay finer if it then has more than 600 000 triangles.
- The surface can use a maximum of 32 000 blocks (16 x 16 x 16 steps each). Approximately 256 MB of clay data is the limit of a part file. If a change of all the clay (for example "Finer", "Solid to clay" or "Smooth all") makes more blocks, the app gives an error and the clay stays as it was. A stroke of a brush does not examine this limit.
- The memory has only the blocks near the surface. The air near a stroke needs no blocks.
- The library divides a long movement of the brush into parts. Thus the memory for one movement stays small.
- If the thread is too slow for the movement of the hand, it joins some positions of the brush. The clay does not come later and later.
- The part gets the clay when you select "Finish sculpture", 20 seconds after the last change, and when you take the headset off.
