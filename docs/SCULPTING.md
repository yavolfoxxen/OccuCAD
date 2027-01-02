# Sculptures

This document describes the sculpt module: digital clay for organic shapes, and the final combination of clay and solids. The reasons are in [DESIGN.md](DESIGN.md#digital-clay).

No person has tested the module in a headset. The limits for the Quest 2 are estimates. The [user guide](USER_GUIDE.md#sculptures) tells you how to use the tools.

## Parts

| Folder | Contents |
|---|---|
| `sculpt/src/` | The library in C++. It does not use Godot. `clay.cpp` has the first brushes and undo, `brush.cpp` the brushes that follow the surface, `pattern.cpp` the patterns of the texture, `deform.cpp` the functions that move large parts, `full.cpp` the functions for the full clay, `hollow.cpp` the empty space, `mask.cpp` the mask, `mesh.cpp` the surface, `levels.cpp` the levels for the display, `file.cpp` the file data, and `combine.cpp` the final combination. |
| `sculpt/gdext/` | The node `VrClay`: commands and display |
| `sculpt/tests/` | Tests of the library. `clay_tests bench` measures the speed. |
| `app/sculpt/` | The sculpt mode for the headset (`sculpt_editor.gd`, and `more_tools.gd` for the line, the places around an axis, the patterns, the pose and similar tools), the shader and the tests |

The CAD core keeps the data of each sculpture in the part, but it does not read the data. If the library is not in the app, `sculpt_editor.gd` gives a message, and all other functions operate.

## The clay

The clay is a grid. Each point of the grid has the distance to the surface: negative in the clay, positive in the air. The library keeps only the values near the surface, in blocks of 16 x 16 x 16 points. `step` is the distance between two points of the grid, in millimetres. Thus the smallest detail is approximately two steps.

Each stroke is one undo step. It keeps only the blocks that changed.

## Commands

`exec(cmd: Dictionary) -> Dictionary` puts a command in a list, and one thread for each node does the commands in sequence. Thus the display does not wait. The signal `finished(command, result)` gives the result: `ok`, and `error` if the command did not work. `ms` is the time of the calculation in milliseconds. `wait()` stops until the list is empty. Do not use it at the start of the mode, because the picture then stops.

The signals `command_started(name)` and `command_failed(name, error)` are for the log: `AppLog.watch(node, "clay")` in `app/app_log.gd` connects them. `point` and `stroke.move` come in each frame, so they have no `command_started`.

Positions and lengths are in millimetres, in the space of the node.

| `cmd` | Fields | Function and result |
|---|---|---|
| `clear` | `step` | New, empty clay |
| `ball` | `center`, `radius` | Adds a ball. This is not an undo step. |
| `stroke.begin` | `tool` ("clay", "smooth", "inflate", "move", "flatten", "crease", "pinch", "twist", "mask", "build", "scrape", "nudge", "texture", "paint", "blend"), `tip` ("ball", "cube", "cylinder"), `reverse`, `mirror`, `mirror_x` | Starts a stroke. `mirror` also does each change on the other side of the plane X = `mirror_x`. `around` (1 to 32) does each change at this number of places around the line with the direction Z through `axis` (`Vector2`). "texture" uses `pattern` ("even", "bumps", "scales", "cracks", "stone") and `grain`, the size of its parts. Its height is 0.35 x `grain` for each stroke. With `reverse`, "smooth" sharpens, "scrape" fills, and "build" carves. |
| `stroke.move` | `pose` (`Transform3D`), `radius`, `strength` (pressure from 0 to 1, multiplied by the time in seconds) | The next position of the brush. This command has no signal. |
| `stroke.end` | | Ends the stroke. |
| `solid` | `faces` (from `Mesh.get_faces()`), `how` ("add", "cut", "common"), `gap`, `protect`, `masked`, `mirror`, `mirror_x`, `around`, `axis` | Adds a closed mesh, removes it, or keeps only the common volume. `gap` makes the mesh larger, up to 2.5 steps. With `protect`, the area of the mesh gets the mask. With `masked`, protected clay does not change: a stamp uses this. `mirror` also uses the mesh on the other side of the plane X = `mirror_x`. All of it is one undo step. |
| `cut` | `point`, `normal` | Removes the clay on the side of the normal |
| `smooth` | `times` | Makes all of the clay smooth |
| `resolution` | `step` | Changes the size of the grid. Two times the step is much faster than other values. |
| `place` | `transform` | Moves, turns and scales the clay. The scale is the same in all directions. |
| `mask.invert`, `mask.clear` | | Changes the full mask |
| `mask.grow` | `steps` (-32 to 32) | Makes the protected area larger, in steps of the grid. Less than 0: smaller |
| `mask.soft` | `steps` (1 to 32) | Makes the border of the mask wider |
| `paint.all` | `color` | All clay without the mask gets this color. Without `color`, the paint goes away. |
| `paint.pick` | `point` | `color`: the paint at this point of the surface. Without paint, the result has no `color`. |
| `pose` | `transform` | Moves the clay without the mask. A soft border of the mask gives a soft joint. The clay can have a maximum of 3 million triangles. |
| `free` | `most` | `mesh`: the surface without the mask, for the display before `pose`. `version`: see `get_state()` |
| `deform` | `how` ("bend", "twist", "taper", "stretch"), `axis` (0 to 2), `amount` | Changes the shape of all the clay. `axis` is the long direction. `amount` is in degrees for "bend" and "twist", and a factor from 0.1 to 10 for the others. |
| `divide` | `point`, `normal`, `path` | Removes the clay on the side of the normal. The file `path` gets the data of this clay, for a new sculpture. `format`: see `data` |
| `shell` | `thickness`, `path` | The file `path` gets the data of a new sculpture: a layer on the area with the mask. The thickness must be two steps or more, and the clay can have a maximum of 3 million triangles. |
| `hollow` | `wall` | The thickness of the wall. It must be two steps or more. 0 fills the clay and removes the openings. |
| `hole` | `point`, `direction` (into the clay), `radius` | Adds an opening. The radius must be 1.5 steps or more. |
| `hole.remove` | `number` | Removes an opening. The first one has the number 0. |
| `inside` | `most` | The surface with the empty space: `mesh` (for an `ArrayMesh`), `space` (false if the wall is too thick), `closed` (the number of empty spaces without an opening), `unused` (the openings that find no empty space) and `version` |
| `point` | `from`, `direction` | Finds the surface on this line. This command has no signal. `get_state()` has the result. |
| `loose` | | Keeps only the largest piece. `count` is the number of pieces that it removed. |
| `data` | `path` | `data`: the clay as text for the part file. With `path`, the text goes to this file, and the result has no `data`. `format`: 4 for clay with paint. Without paint: 3 for clay with more than 8000 blocks, 2 if the clay has an empty space or a mask, or 1. `version`: see `get_state()`. |
| `load` | `data` or `path`, `remove` | Reads this text again. `remove` deletes the file after that. |
| `write` | `path`, `most`, `color` | Writes a PLY file with triangles. With `color` (of the places without paint), the file of a sculpture with paint has colors. `most` is the largest number of triangles. If it is necessary, the file gets a lower resolution. Without `most`, clay with more than 4 million triangles also gets a lower resolution, and the result has its `step`. The result has `closed` (see `inside`). Hollow clay with a lower resolution is full, and `full` is then true. |
| `mesh` | `most` | Gives the surface as `points` (each point one time), `sizes` (the number of corners of each face, always 3) and `corners` (the point numbers, counterclockwise from outside). `closed` and `full` are the same as for `write`. |
| `combine` | `parts` (Array of `id`, `path`, `solid`, `how`), `folder`, `show`, `most` | The final combination, see below |
| `undo`, `redo` | | The clay has its own list of steps |
| `cancel` | | Stops the slow command. The clay is then as before. |

`get_state()` gives `busy`, `waiting`, `command`, `progress` (0 to 1), `can_undo`, `can_redo`, `empty`, `step`, `triangles`, `touch` (the distance from the brush to the surface, negative if the brush touches the clay), `version` (it goes up with each change), `mask` (true if there is a mask), `wall`, `holes` (an Array with `point`, `direction` and `radius`), `hit`, `point` and `normal` (the result of the command `point`) and `box`.

With `most`, the `mesh` in the result of `inside` and `combine` has a maximum of approximately `most` triangles. It is only for the display.

`look(eye, forward, most) -> int` selects the triangles of the display, and gives their number in the view. `app/sculpt/clay_display.gd` calls it 10 times each second:

- The surface is a tree of areas. An area of level 0 has 64 steps on each side and all triangles. An area of the next level is two times larger and uses each second value of the grid. Thus it has approximately the same number of triangles. Level 4 is the highest.
- The selection starts with level 4. It divides the area with the largest triangles in the view, until they are smaller than a pixel or the view has `most` triangles.
- The library makes the triangles of the selected areas in its thread. Until they are ready, the display shows other areas at the same place.
- Areas behind the user get fewer triangles. The display removes an area 5 seconds after its last use.
- The limit for all sculptures is 250 000 triangles. If the picture has less than 45 frames per second for 2 seconds, the limit decreases, to a minimum of 50 000. It stays until the app stops.
- The selection does not change the clay or the files.

If `load` cannot read the data, for example from a newer version, it gives an error. The app then does not edit this sculpture, and the part keeps the data.

## The mask

The mask is a number from 0 (free) to 255 (protected) for each value of the grid. It is only in blocks with a surface. The brush "mask" gives full protection to 0.7 of its radius, and then a soft border.

All brushes, `smooth`, and `solid` with `masked` obey the mask. `Clay::guard()` gives the protection of each value in a box. Far from the surface, it uses the protection of the nearest surface, in cells of 4 steps. "Move", "Pinch" and "Twist" decrease the movement by this protection. The other brushes decrease the change of the value. `cut` and `solid` without `masked` do not obey the mask.

The mask moves with the clay, and a different resolution keeps it. With a mask in the area, one movement of a brush with a radius of 16 steps needs 3 to 7 ms on a PC.

## Paint

`paint.cpp` has the colors. A color belongs to each second grid point in each direction, so a border between two colors is two steps wide or more. Only points near the surface have a color. A place without paint has the color of the sculpture.

- The colors follow the surface. New surface gets the color beside it. The surface of a deep cut has no paint.
- `stroke.begin` and `solid` use `color` for "paint" and for new clay. Without it, new clay has no paint. With `reverse`, "paint" removes paint.
- "blend" mixes the colors in the brush.
- The mask protects its colors.
- In the display, a mesh has the color in `COLOR`, 1 - mask in its alpha value, and the opacity of the paint in `UV.x`.

## Hollow clay

The grid always contains the full clay. The clay also keeps the thickness of the wall and the openings. The library calculates the empty space when it is necessary: for `inside`, `write` and `mesh`. Thus the empty space follows all changes of the surface.

1. For each value deeper than 2 steps, the library finds the distance to the nearest corner of the surface. In a test with an organic shape, the error of the wall was less than 0.3 steps.
2. Each opening is a cylinder. 17 lines through it find the start of the empty space and the wall on the other side. The cylinder stops between them.
3. An empty space with less than 64 cubes of the grid is not useful, and the clay stays full there.

A change of the size does not change the thickness of the wall or the diameter of the openings. If the wall is then thinner than two steps, the command gives an error and changes nothing.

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

If a sculpture has paint, the results have colors. `combine` writes a PLY file with `red`, `green` and `blue` for each point, and `bare` for each triangle. A triangle with `bare` = 1 has the color of the object. The wall that a sculpture cuts in a solid also has the color of the object.

## Speed and limits

We measured these times on a PC with one thread. A Quest 2 is possibly four times slower.

| Operation | Time |
|---|---|
| One brush movement, 147 000 triangles, brush radius 10 steps | 0.4 to 1.8 ms |
| One brush movement, 147 000 triangles, brush radius 20 steps | 2 to 8.5 ms |
| One brush movement, 377 000 triangles, brush radius 32 steps | 7 to 28 ms |
| Finer clay | 0.8 to 2.2 s |
| Empty space, ball of 100 mm with 141 000 triangles | 0.8 to 1.5 s |
| Empty space, ball of 100 mm with 566 000 triangles | 3 to 4 s |
| Combination of a box and clay with 377 000 triangles | 3.6 s |

- The paint of a very large sculpture uses a maximum of 200 MB more, if all of its surface has paint.
- The app does not make the clay finer if it then has more than 10 million triangles, because the calculation would take too long.
- The surface can use a maximum of 100 000 blocks (16 x 16 x 16 steps each). This is approximately 40 million triangles and 800 MB. The headset does not have much more memory for an app.
- If a change of all the clay (for example "Finer", "Solid to clay" or "Smooth all") makes more blocks, the app gives an error and the clay stays as it was. If a stroke or a different change makes more blocks, the app halves the resolution immediately. There is no undo for this. A stroke then continues. `command` in `get_state()` is "coarser" at this time, and the signal `finished` comes with this name.
- Clay with 26 million triangles needs approximately 0.8 GB for the full app on a PC. The first file data needs 3 s, and the next one 0.3 s, because only the changed parts are new.
- The memory has only the blocks near the surface. The air near a stroke needs no blocks.
- The library divides a long movement of the brush into parts. Thus the memory for one movement stays small.
- If the thread is too slow for the movement of the hand, it joins some positions of the brush. The clay does not come later and later.
- The part gets the clay when you select "Finish sculpture", 20 seconds after the last change, and when you take the headset off. If you do not stop for 20 seconds, the part gets the clay between two strokes, each 2 minutes.
