# Interface of the OccuCAD core

Version 1. The CAD core thread owns the interface. Tell that thread if you need a change. [FILE_FORMAT.md](FILE_FORMAT.md) has the format of the saved files.

Each module must run without the other modules. Use a fake `VrCad` object for tests. [CONTRIBUTING.md](../CONTRIBUTING.md#folders) has the folders and owners, and [BUILD.md](BUILD.md#preparation) has the versions.

## Units and axes

- The core uses millimetres and degrees. Z is up.
- The VR interface can show and read lengths in inches. It converts them before it sends an expression to the core. The core and the files stay in millimetres.
- Sketch points are `[x, y]` on the sketch plane, in millimetres.
- Put all model nodes below one `Node3D` with the name `ModelRoot`.
- `ModelRoot` changes the axes: `basis = Basis(Vector3.RIGHT, -PI/2).scaled(Vector3.ONE * 0.001 * zoom)`.
- Meshes from the core are in core coordinates. Do not convert them again.

## The `VrCad` node

The app makes one node of the class `VrCad`. It is available at `/root/Main/Cad`.

| Member | Function |
|---|---|
| `exec(cmd: Dictionary) -> Dictionary` | Does one command. The result always has `ok: bool`. If `ok` is false, `error: String` has a text for the user. |
| `get_state() -> Dictionary` | Gives the document. See "State". The function gives the same Dictionary again if nothing changed. Do not change it. |
| `body_mesh(body: int) -> ArrayMesh` | Surface 0 has triangles with normals. |
| `body_edges(body: int) -> ArrayMesh` | Surface 0 has lines (`PRIMITIVE_LINES`). |
| `bodies_edges(bodies: PackedInt32Array) -> ArrayMesh` | The same for some solids, in one surface. Thus the edges of all solids need one draw call. |
| `pick_face(body: int, triangle: int) -> int` | Changes a triangle number to a face number. Gives 0 if there is no face. |
| `pick_edge(body: int, point: Vector3, radius: float) -> int` | Gives the nearest edge number, or 0. |
| `support_faces(body: int, print_face: int, limit: float) -> Dictionary` | Finds the triangles that need support on a 3D printer, with `print_face` at the bottom. `limit` is the angle to the printer in degrees. Gives `triangles` (PackedVector3Array, 0.02 mm in front of the face) and `area`. The triangles of a round face are not exact. Thus a triangle less than 1 degree below the limit is not in the result. |
| `pick_ray(body: int, from: Vector3, dir: Vector3) -> Dictionary` | Finds the nearest triangle of a solid on a ray. Gives an empty dictionary if there is none. If not, it gives `position`, `normal` (it points out of the solid), `triangle` and `face`. Use this, and do not make a `TriangleMesh` from `body_mesh`: that stops the picture for some frames. |
| `pick_edge_ray(body: int, from: Vector3, dir: Vector3, angle: float) -> Dictionary` | Finds the edge that is nearest to a ray. `angle` is the largest distance from the ray, divided by the distance from `from`. Gives `edge` (0 if there is no edge), `point` and `angle`. |
| `calculating() -> float` | The seconds since the last change of the solids, or 0 if the result is ready. A new command stops the calculation. An export waits 5 seconds or less for the solids, and `sketch.project` 2 seconds. Then they give an error, and the user can try again. |
| `save_status() -> Dictionary` | `busy`: a save with `background` is not complete. `error`: when `busy` is false, the error of an earlier save with `background`, or "". The core gives each error one time, here or in `last_error` of `save`. This method does not write in the log. |
| `fit_triangles(pair: int) -> PackedVector3Array` | The triangles of one pair of `fit.state`: the surface of the overlap, or the parts of the faces with a gap that is too small. |
| `touch_triangles() -> PackedVector3Array` | The parts of the faces that are in a different solid, for the last `touch.state` |
| `plate_mesh(object: int) -> ArrayMesh` | An object of the last `plate.objects`. It is on its print side, the centre of its box is at X = Y = 0, and its bottom is at Z = 0. |
| `thin_triangles(object: int) -> PackedVector3Array` | The thin parts of the faces of one object of `thin.state`. They are a small distance in front of the faces, so that the colors are visible. Maximum: 100,000 triangles for each object. If there are more, the function joins small triangles. |
| `face_triangles(body: int, face: int) -> PackedVector3Array` | Gives the three corners of each triangle of a face. Face 0 is the full body. |
| `edge_points(body: int, edge: int) -> PackedVector3Array` | Gives the points of one edge. |
| signal `state_changed(state: Dictionary)` | The document changed. The core sends it one time in each frame, at most. |
| signals `command_started(name: String)`, `command_failed(name: String, error: String)` | A command starts, or it gives an error. `app/app_log.gd` writes these in the log. Do not call a command in them. The nodes of the clay, the meshes and the scans have the same signals, and `AppLog.watch(node, mode)` connects them. Their names in the log start with the mode, for example `clay.ball`. `app/mode_log.gd` writes the start and the end of each mode, and the longest frame in its first 3 seconds. `app/sculpt/clay_display.gd` writes the number of triangles of the clay after each stroke and each 30 seconds. |
| signal `model_changed(result: Dictionary)` | New solids are ready. `result` has `bodies: Array[int]`, `errors: Dictionary` (feature id to text), `ms: float` and `changed: Array[int]` (bodies with a new mesh). For the log: `features` and `calculated` (number of all features, and of those that the core calculated in this run), `slowest` (feature id), `slowest_ms` and `mesh_ms`. |

The core calculates solids on a second thread. `exec` returns before the solids are ready.
Sketch commands are immediate.

`Ref` is `{"geo": int, "pos": int}`. A `Ref` from a snap hit also has `kind`, and `geo2` for an intersection. Send it back without changes. Positions: 0 curve, 1 start, 2 end, 3 center, 10+i spline point i.
Geometry -1 is the X axis. Its start is the origin. Geometry -2 is the Y axis.

`expr` is a text such as `"12.5"`, `"width/2 + 3 mm"`, `"1 in"` or `"30"`. It can use variables.
The units are `mm`, `cm`, `m`, `in` and `deg`. Put a unit only after a number or a fraction: `3/8 in` is 9.525, and `1 1/2 in` is 38.1. A variable cannot have the name of a function or a constant. The functions are `sin`, `cos`, `tan` (degrees), `sqrt`, `abs`, `floor`, `ceil`, `round`, `min` and `max`. `min` and `max` have two or more values with a comma: `max(w / 4, 5)`. A variable can have the name of one of the last five, because a function always has a `(`. The constant is `pi`. The operators are `+ - * / ^` and parentheses.

Add `"live": true` to a command that repeats while the user moves a hand. The core then keeps one undo step for the full movement.
The core keeps the last 200 undo steps. `new` and `load` are also undo steps. `sketch.open` and `sketch.close` are not, and they keep the Redo steps.

### Document commands

| `cmd` | Fields | Result |
|---|---|---|
| `new`, `undo`, `redo` | | |
| `save`, `load` | `path`. For `save`, also `background` (bool, optional). For `load`, also `first` (bool, optional) | With `first`, the history starts with this part: there is nothing to undo. With `background`, a different thread writes the file, and the command does not wait. The result then has `last_error`: the error of an earlier save of this type, or "". A later `save` without `background`, a `load` and the end of the app wait until the file is complete. |
| `export` | `path`, `body` (optional, for one solid), `meshes` and `skip` (optional), `sketch` (for DXF), or `body` and `face` (for DXF) | The end of `path` selects the format. See "Files of other programs". The app replaces an old file only after it writes the complete new file. If the export fails, the old file stays. `meshes` adds objects from PLY files, for example sculptures: `path`, `name`, `color` and `body` (optional: the solid that gives the print side). A STEP, IGES or BREP file cannot contain them. `skip` has the bodies that do not go into the file. `plate` (optional bool): use the places of the print plate. Then each item of `meshes` without a `body` needs the `id` of the sculpture. |
| `export_stl`, `export_step`, `export_3mf` | `path`, `body` (optional) | The same as `export`, but the name of the command selects the format. |
| `import` | `path`, and optional: `op` ("new"), `body`, `name`, `scale`, `rx`, `ry`, `rz`, `at`. For a saved part also `set`, see "Inserted parts". | `feature`, `name`. For a DXF or an SVG file: `sketch`, `ids`, and possibly `skipped`. Only for SVG: the optional field `shape`. |
| `group.begin`, `group.end` | `name` (optional, for `group.begin`) | All commands between them are one undo step. `undo` closes an open group. `name` tells the user what the step is. Without it, the core makes a name from the commands. A new feature always gives its own name. |
| `group.cancel` | | Closes the group and brings back the part, the open sketch and the Redo steps from the time of `group.begin`. It is not an undo step. |
| `mesh.get` | `feature` (of the type `mesh`) | `points`, `sizes`, `corners`, `sharp` and `smooth`. See "Meshes". This command does not change the part. |
| `mesh.read` | `path` (`.stl`, `.obj`, `.ply` or `.3mf`), `scale` (optional), `most` (optional, 4 to 20000; 6000 without it) | The same fields as `mesh.get`, but not `smooth`. Also `triangles` (their number in the file) and `fewer` (true if the core decreased their number). Use it for a file that `import` refuses, for example because it has holes. The faces point to the outside. The file can have a maximum of 100 000 triangles. This command does not change the part, and it waits for the result. |
| `var.set` | `name`, `expr` | `value` |
| `var.rename` | `name`, `new_name` | |
| `var.delete` | `name`, `keep_value` (optional) | If a size uses the variable, there is an error. With `keep_value` (true), each of these sizes gets the expression of the variable. |
| `measure` | `body` (optional), `feature` (optional: the body immediately after this feature) | `volume`, `center` (the centre of gravity), `min`, `max` |
| `fit.start` | `bodies` (optional: two ids or more; without it, all visible solids), `gap` (optional: the smallest permitted gap in mm, 0 to 100) | `total`: the number of pairs. See "Examine the fit". |
| `fit.state` | | `running`, `done`, `total`, `pairs` |
| `fit.stop` | `clear` (optional bool) | Stops the calculation. The pairs until now stay, but not with `clear`. |
| `pins.info` | `feature` (a `pins` feature, a split or a lid with screws) | `split`, `origin`, `x`, `y`, `normal` (the axes of the cut face, where this face is now), `face` (the triangles of the cut face: x and y of each corner) and `places` (the pins, also with "auto") |
| `joint.set` | `joint` (the id, to change a joint) or `body` (the solid that moves), `to` (the solid that holds it, 0: none), `on` with `face` or `edge` (the solid and the element that give the axis); `kind` (`hinge`, `slide` or `cylinder`), `angle` and `distance` (optional limits: two numbers that contain 0, or an empty list to remove them), `flip` (bool: the opposite direction), `gear` (a second joint that turns with this one, 0: none), `ratio` (0: from the teeth of two gears, or of a gear and a rack) | Gives `joint`. See "Joints" |
| `joint.teeth` | `feature` (a gear with `mate`) | Makes the joints of this gear and of its first gear, and connects them. A rack gets a slide. Joints that are there already stay. |
| `joint.delete` | `joint` | Deletes a joint. |
| `measure.add` | `a`, `b`, optionally `c`, `name`, `of` | Keeps a measurement in the part. `id`, `name`, `value`. See "Kept measurements". |
| `measure.set` | `id`, and `name`, `hidden` (bool) or `of` | Changes a kept measurement. A new name also changes in all sizes that use it. |
| `measure.delete` | `id` | Deletes a kept measurement. There is an error if a size uses its name. |
| `view.set` | `name`, `data` (Dictionary, 20 kB or less) | Keeps a view in the part. The core only keeps the data. The same name replaces the view. |
| `view.rename`, `view.delete` | `name`, and `to` (the new name) | Changes the name of a view, or deletes it. |
| `joint.axis` | `on`, and `face` or `edge` | `at` and `dir` of the axis, and `flat`. It gives an error if the element has no axis. |
| `joint.move` | `values` (joint to `[angle, distance]`), and optional `joint` with `angle` or `distance`, and `touch` (bool) | The new `values` in their limits, and `poses`: the solids that are not at their normal position, with 12 numbers (a matrix with 3 rows). With `touch`, the core also looks for solids that go into each other. |
| `touch.state` | | `serial` (a new number for each result), `running`, and `pairs` of solids. `touch_triangles()` gives the red parts. |
| `touch.stop` | | Stops the calculation and removes its result. |
| `plate.objects` | `skip` and `meshes` (optional, the same as for `export`) | The objects of a 3D print, turned to their print sides. `objects` has for each one: `id` (the solid, or the sculpture), `name`, `color`, `size` (X, Y, Z in mm), `outline` (the convex outline from above, with its centre at 0, 0) and `side_gone` (the print side is gone, so the object is not turned). In `meshes`, `id` is the number of a sculpture without a solid. |
| `plate.arrange` | `width`, `depth`, `gap` (5 if not given), `copies` (optional: id to number, 0 to 100), `only_new` (optional bool) | Puts the objects of the last `plate.objects` on the plate, without overlaps. It uses the boxes around the objects, and turns them by 0 or 90 degrees. With `only_new`, the objects that have a place stay. `outside` is the number of objects that do not fit. They go to the right of the plate. The maximum is 200 objects. |
| `plate.set` | `objects`: id to a list of `[x, y, angle]` | The places of the copies of some objects. An empty list takes the object off the plate. The others stay. Use `live` and `name` to make one undo step from many commands. |
| `plate.clear` | | Removes all places. |
| `thin.start` | `limit` (the smallest permitted wall in mm, 0.01 to 100), `bodies` (optional; without it, all visible solids), `files` (optional: `{id, path}` of PLY files with the triangles of sculptures) | `total`: the number of objects. See "Find thin walls". |
| `thin.state` | | `running`, `progress` (0 to 1), `total`, `objects` |
| `thin.stop` | `clear` (optional bool) | Stops the calculation. The objects until now stay, but not with `clear`. |
| `part_info` | `body` or `skip` (optional, the same as for `export`) | `solids` (the number of separate solids) and, if there is a solid, `min` and `max` of the full part in mm. Use it before an export. |
| `measure_between` | `a`, `b`: each one is `{body, face}`, `{body, edge}`, `{body, edge, at}` with `at` = `middle` or `center`, or `{point: [x, y, z]}`. Optionally `c` (three points), `longest` (bool) | `distance` (the shortest), `points` (the two nearest points), `angle` (0 to 90 degrees). There is no `angle` if an item has no direction, for example a sphere. If an item is round, `centers` and `center_points` are the same from its axis. The other item must have an axis, or be a point, a straight edge or a parallel flat face. With `longest`: the greatest distance `longest`, and `longest_points`. With `c`: only `angle` at the point `b` (0 to 180 degrees), and three `points`. |
| `face_info` | `body`, `face` | `feature` (the feature that made the face, or 0), `radius` (0 if the face is not a cylinder or a sphere), `planar`, `kind`, `area`, `origin`, `normal`, `xdir`, `centers`. A sketch on a flat face has its origin at `origin` and its X axis along `xdir`. `centers` has the centers of the round edges of a flat face. |
| `feature.copies` | `feature` (a line, round or path pattern) | `copies`. See [Line pattern](#line-pattern) |
| `face_corners` | `body`, `face` (flat) | `corners` of the outline, in the axes of a sketch on this face. Each one has `at`, `edges` (the two straight edges) and `in` (for each edge, the direction into the face). A fillet can be between the two edges. `most` is the largest distance from the edges for a point at each corner. `centers` has the `edge` and the center (`at`) of each round edge of the face. If the outline is one circle, `round` has `edge`, `center` and `radius`. |
| `edge_group` | `body`, and `face` (also with `all`), or `edges` (also with `same`), or nothing more | `edges`. With `face`: all sharp edges of the face, also of its holes. `all` (true) adds its smooth edges. With `edges`: these edges and all sharp edges that continue from them in the same direction (2 degrees). `same` (true): all edges with the same length, direction, radius and type of corner (inner or outer). Without the two: all sharp edges of the solid. An edge is sharp if its two faces have an angle there. |
| `screw_sizes` | | `sizes`: for each screw `screw` (its name), the diameters `fine`, `normal`, `coarse`, `thread`, and the head diameters `counterbore`, `countersink` |
| `face_features` | `body` | `features`: for each face of the body, the feature that made it, or 0. The first number is for face 1. Use this for many faces. It is much faster than `face_info` for each face. |
| `edge_info` | `body`, `edge` | `feature` (the feature that made the edge, or 0), `kind` (`line`, `circle` or `curve`), `radius` (0 if the edge is not a circle), `length`, `middle` |
| `eval` | `expr` | `value`. Use it to examine text from voice or the number pad. |

### Kept measurements

An end `a`, `b` or `c` is one of these:

- `{body, face}` or `{body, edge}`.
- `{body, edge, at}`. `at` is `start`, `end`, `middle` or `center`.
- `{body, point: [x, y, z]}`: a corner, or the middle or the center of an edge, at this position. Other positions give an error.
- `{point: [x, y, z]}`: a fixed position.

The ends follow their solids, in the same way as the edges of a fillet. `c` is only for an angle between three points.

`of` selects the value: `shortest`, `longest`, `centers`, `angle` (degrees), or `x`, `y` or `z` (the distance along this axis). Without `of`, the core uses `centers` for round items, `angle` for items that touch, and `shortest` for all others.

Without `name`, the core gives a name, for example `distance_1`. Each `expr` of a sketch or a feature can use the name. A variable cannot. These rules prevent a loop:

- The feature gets the value of the solids before this feature.
- The value must not change after that. If this feature or a later feature changes it, that feature has no effect and shows an error.

### Sketch commands

| `cmd` | Fields | Result |
|---|---|---|
| `sketch.begin` | `plane` ("XY", "XZ", "YZ") and `offset` (expr, optional), or `body` and `face`. For an inclined plane, see "Sketch planes" below. | `sketch` |
| `sketch.open` | `sketch` | A copy that follows a different sketch gives an error. |
| `sketch.preview_plane` | the fields of `sketch.begin`, and optionally `sketch` | `origin`, `normal`, `xdir`, and `angle` or `end`. It changes nothing. |
| `datum.preview` | the fields of a `datum`, and optionally `feature` for a change of this object | `origin`, `normal`, `xdir`, `size`, `solutions`. It changes nothing. |
| `sketch.set_plane` | `sketch`, and the plane as in `sketch.begin`. Also, or only: `turn` (0, 90, 180 or 270) and `over` (bool) | Puts a finished sketch on a different plane. See "Sketch planes" below. |
| `sketch.release` | `sketch` | Makes a copy independent. |
| `sketch.import` | `path` of a DXF or an SVG file, and for SVG optional: `shape` | `ids`, and possibly `skipped`. See "Files of other programs". |
| `sketch.close` | | |
| `sketch.add` | `kind`, `points`, `refs` (optional, one Ref or null for each point), `radius`, `sides`, `construction` | `ids` |
| `sketch.delete` | `ids` | |
| `sketch.construction` | `ids`, `on` | |
| `sketch.add_point` | `geo`, `point` | Adds a point to a spline, at the nearest position on the curve. The other points and their constraints stay. The copies of the spline (mirror, pattern) also get the point. |
| `sketch.remove_point` | `geo`, `pos` | Removes a point of a spline. `pos` is 1, 2 or 10+i. Two points must stay, or three for a closed spline. |
| `sketch.trim` | `geo`, `point` | A circle becomes an arc with the same id. If the curve has copies (mirror, round pattern), the full curve stays as a guide line. A horizontal line keeps its `distance_y`, and a vertical line keeps its `distance_x`. |
| `sketch.fillet` | `radius` (expr), and the corners: `a`, `b` (ids of lines or arcs), or `ids` (each corner between these lines and arcs), or `points` (Array of `{geo, pos}`: the corner at each point). `ids` and `points` can be together. | `ids`: the arcs. The first arc gets a `radius` constraint, and the other arcs are `equal` to it. A guide point at the old corner keeps the constraints and the dimensions. If one corner is not possible, nothing changes. |
| `sketch.chamfer` | `distance` (expr), and the corners as in `sketch.fillet` | `ids`: the new lines. For an arc, the distance is the length of the straight line from the corner. Two guide lines of equal length go from the old corner to the ends of the new line. The first one has the `distance`. |
| `sketch.mirror` | `ids`, `axis` (Ref) | `ids`. A point on the mirror line is connected to its copy. A curve that is its own copy gives no new curve. |
| `sketch.polar` | `ids`, `center` (`[x, y]`), `count`, `angle` (360 if you do not give it) | `ids`. Each copy follows its initial curve with one `rotated` constraint. If there is no point at the center, the core adds a locked guide point. |
| `sketch.linear` | `ids`, `step` (`[x, y]`), `count` (with the initial curves), `distance` (expr, optional) | `ids`. A guide line gives the direction and the distance between the copies. `step` is its direction, and its length if you do not give `distance`. `distance` becomes a dimension of the guide line. Each copy follows its initial curve with one `shifted` constraint. |
| `sketch.copy` | `ids`, `delta` (`[x, y]`), `base` (Ref) and `ref` (Ref or snap hit, both optional) | `ids`. The copy gets the constraints between the selected curves. If you give `base`, a point of the curves, and `ref`, the copy of this point is connected to `ref`. A copy of a model edge can move. |
| `sketch.split` | `geo`, `point` (`[x, y]`) | Divides a line, an arc, a spline or a part of an ellipse at the point. The result has `ids`: the curve and the new part. The two parts stay connected. A length, `horizontal` and `vertical` of a line are then between its two outer points. |
| `sketch.scale` | `center` (`[x, y]`), and `factor` (expr), or `from` (`[x, y]`) and `distance` (expr). Optional: `ids` | Makes the curves larger or smaller. `distance` is the new distance from `center` to the point `from`. Without `ids`, all curves change, but not the copied model edges. The dimensions between the curves get new values. A constraint to a different curve stays only if it is still correct. |
| `sketch.turn` | `ids`, `center` (`[x, y]`), `angle` (expr, degrees) | Turns the curves. The constraints between them stay. `horizontal` and `vertical` change if necessary, for example into an `angle` with the X axis. A constraint to a different curve stays only if it is still correct. |
| `sketch.extend` | `geo`, `point` | Makes a line or an arc longer to the next curve. `point` selects the end. The new end gets `point_on` or `coincident`. A length dimension of the line goes away. |
| `sketch.extension` | `geo`, `point` | `line` (points of the part that `sketch.extend` adds, or `[]`), `pos` (the end) and `other` (the id of the next curve). It changes nothing. |
| `sketch.offset` | `ids`, `distance` (expr, + is out) | `ids`. Each copy gets the distance as a dimension, if the dimension is not redundant. Where the initial curves are `tangent`, the copies are also `tangent`. This command, `sketch.mirror` and the patterns give an error if they connect too many curves (2000 equations). |
| `sketch.project` | `body`, and `edges`, `corners` or `face` (or more than one), or `cut` with `faces` (optional), `solid` (optional) | `ids`. Copies model edges and corners into the sketch. `corners` is an Array of `[x, y, z]`. The core uses the corner of the body that is nearest to each point. A corner becomes a point. `face` is a number, and copies all edges of this face. If the face later has more or fewer edges, the sketch gets or loses the lines. This stops when the user deletes or trims one of them. The copies are locked. They follow later changes of the model. The edge must be in the solid before the sketch in the history. If not, the command gives an error. With `cut` (true), it copies the lines where the sketch plane cuts the faces in `faces`, or all faces of the body without `faces`. They follow the solid too. If the sketch already has a line, `ids` contains its id. If the plane does not cut the solid, there is an error. |
| `sketch.text` | `geo`, `text`, `outline` | Changes the letters of a text. The base line and its constraints stay. |
| `sketch.guide` | `from`, `to`, `tolerance` (degrees), `near` (line ids) | `type` ("" , "horizontal", "vertical", "parallel", "perpendicular"), `geo`, `point`. Send the result as `guide` in `sketch.add` of a line. |
| `sketch.middle_line` | `curves`: two lines or axes, `pick`: 0 or 1 (only for lines with an angle) | `ids`. A guide line in the middle between the two lines. |
| `sketch.cross_line` | `geo`: the curve, `from` (point) or `ref` (Ref of a point), `near`: the place on the curve that the user selects, `to`: the end if the line starts on the curve, `on`: the line starts on the curve at `near` | `ids`, `on`. A line that is perpendicular to the curve. |
| `sketch.divide` | `geo`: the curve, `count`: 1 to 100, `ends`: the first and the last point are at the ends | `ids`. Points at equal lengths along the curve. |
| `sketch.show` | `op`: `middle_line`, `cross_line` or `divide`, and the fields of that command | `lines`, `points`, `on`. Only for a picture: the sketch does not change. |
| `sketch.constrain_all` | `type`: `parallel`, `equal`, `horizontal`, `vertical`, `same_line`, `same_centre`, `symmetric` (the last Ref is the mirror line or point) or `even`, `refs`: Array of Refs | `constraints`: the new ids, `left`: the number of constraints that do not agree with the sketch, `removed`. Adds no redundant constraint. The first Ref is the master. |
| `sketch.touching` | `kind` (`circle`, `arc` or `line`), `curves` (2 or 3 ids: lines, circles, arcs or axes), `points` (one near each curve), `radius` (for 2 curves) | `solutions`: Array of `{line, at, radius}`. The nearest one to `points` is the first. `at` has the point on each curve. Does not change the sketch. |
| `sketch.touch` | The same, and `pick` (number of the solution) | `ids`. Draws this solution with its tangent constraints. `radius` becomes a dimension. |
| `sketch.free` | `refs`: Array of Refs, `formulas`, `only_weak` (optional) | `constraints`: the sizes that hold these elements. They become references, so that `sketch.drag` can move the elements. Sizes with a formula or a name stay, unless `formulas` is `true`. Use a group for the full pull. |
| `sketch.hold` | `constraints`, `step` (optional) | The references control the sketch again. The new lengths follow the step (mm), if that is possible. |
| `sketch.set_values` | `values`: Array of `{constraint, expr}`, `factor` (optional) | Changes some sizes in one solve. `factor` changes all lengths of the sketch first. If the values do not agree, nothing changes, and the error can have `with`. |
| `sketch.complete` | `ids` (optional: only these curves), `constraints`, `sizes` (optional, `false`: do not add them) | `constraints`, `sizes` (Arrays of the new ids), `dof`. Adds the constraints that the geometry already obeys, then the sizes that are necessary. The sketch does not move. The new sizes have `weak: true`: if a new constraint does not agree with them, `sketch.constrain` removes them and gives their ids in `removed`. A new value makes a weak size a usual size. |
| `sketch.constrain` | `type`, `a`, `b`, `c` (Refs), `expr`, `reference` or `or_reference` (optional) | `constraint`. With `reference: true`, a dimension only shows its value and needs no `expr`. With `or_reference: true`, the core does this only if the sketch already sets this size, and the result then has `reference: true`. If old constraints do not agree with the new one, the error or the result has `with`, an Array of their ids. |
| `sketch.set_value` | `constraint`, `expr`, `sketch` (optional) | With `sketch`, it changes a sketch that is not open. |
| `sketch.reference` | `constraint`, `on` | Makes a dimension a reference (`on: true`), or makes it control its size of now. |
| `sketch.name_size` | `constraint`, `name` | Gives a name to a reference dimension. Later sketches and features can use it in expressions. A sketch cannot use its own results or the results of later sketches. Thus there is no loop. A variable cannot use a named size. |
| `sketch.unconstrain` | `constraint` | |
| `sketch.wall` | `sketch`, `thin`, `thin_side` | `lines`: the outline of the wall, one Array `[x, y, x, y, ...]` for each edge. It changes nothing. |
| `sketch.areas` | `sketch` (optional), `feature` (optional) | `areas` and `lost`. See "Selected areas of a sketch". |
| `sketch.drag` | `geo`, `pos`, `to`, `ref` (optional). Or `refs`, `delta`. Also `live: true`. | Moves a point, a line, or the edge of a circle or an arc (its radius) to `to`. `ref` is the `ref` of a snap hit: the core then also adds the correct constraint. With `refs` (an array of `{geo, pos}`), all these points and curves move by the distance `delta`. A projected edge does not move. |
| `sketch.middle` | `ids` | `from` (the middle of the box around these curves), `to` (the middle of the flat face below them, or the origin), `face` (bool). If more than one face is on the sketch plane, the nearest one counts. It changes nothing. |
| `sketch.snap` | `point`, `radius`, `mask`, `grid`, `anchor` (optional), `exclude` (optional), `solid` (optional), `all` (optional) | `hits`: Array of `{kind, point, ref}`. The best hit is first. `exclude` is a point `{geo, pos}` that moves. The result then does not contain its curve or the curves that are connected to it. With `all: true`, it also contains hits on all edges of the visible solids before the sketch. With `solid: true`, it contains only the edges on the sketch plane, or all edges if the plane has none. Such a hit has `line` (the points of the edge), and its `ref` has `body` and `edge` with `geo: 0`. An intersection can also have `body2` and `edge2`. |
| `sketch.model` | `version` (optional) | `version`, `lines`: the edges of the visible solids before the sketch, on its plane. Each line has `body`, `edge`, `type` (line, circle, arc, spline or point), `line` (points), `points` (Array of `{pos, kind, p}` with the kind point, middle or center) and `radius` for a circle or an arc. An edge at a right angle to the plane is a point. If two edges give the same line, the result has one of them. It has 3000 lines or less, and `more` is true if there are others. The visible construction objects before the sketch are also in the list, with `datum: true`, their id in `body`, and `edge: 0`: a point, the line of an axis, or the line where a plane meets the sketch plane. With the `version` of the last result, `lines` is absent if nothing changed. |
| `sketch.use` | `body`, `edge`, `pos` (optional) | `ref`: `{geo, pos}`. Makes the guide line of an element of `sketch.model`, or uses the line that the sketch already has. For the middle of a line (`pos` 3), it also makes a guide point. |

Kinds for `sketch.add` and the points that they use:

| `kind` | Points |
|---|---|
| `point` | position |
| `line` | start, end |
| `rect` | corner, opposite corner |
| `rect_center` | center, corner |
| `circle` | center, point on the circle. Or center and `radius`. |
| `circle3` | three points on the circle |
| `arc3` | start, point on the arc, end |
| `arc_center` | center, start, end (counterclockwise) |
| `arc_tangent` | start, end. `refs[0]` is the end point of the last line or arc, for example `{"geo": 3, "pos": 2}`. The arc starts there and is tangent to that line or arc. The core adds the tangent constraint. Error if the end is on the tangent line. |
| `rect3` | the two ends of the first side, and a point that gives the width |
| `arc_slot` | center of the curve, center of the start, center of the end, counterclockwise. `radius` is half of the width. The curves are the outer arc, the end, the inner arc and the start |
| `spline` | two points or more. A point that is less than 0.001 mm from the point before it is ignored. With four points or more, and the last position equal to the first, the spline is closed and smooth |
| `ellipse` | center, end of the first axis, end of the second axis. Only the distance of the third point from the first axis is important. As an alternative to the third point, `radius` gives half of the second axis. |
| `polygon` | center, corner. `sides` gives the number of sides. |
| `slot` | center 1, center 2. `radius` gives half of the width. |
| `text` | start and end of the base line. Also send `text` (the words) and `outline`. |

Send the `ref` of the used snap hit in `refs`. The core then adds the correct constraint (coincident, point on curve, tangent or perpendicular). If the `ref` has `body` and `edge`, the core first copies the edge as a guide line. If the sketch has this copy already, the core uses it. The number `edge` is for the solid before the sketch. Thus use the `ref` as it is, and do not use the number for other commands.

Constraint types: `coincident`, `point_on`, `horizontal`, `vertical`, `parallel`, `perpendicular`, `tangent`, `equal`, `symmetric`, `distance`, `distance_x`, `distance_y`, `radius`, `diameter`, `angle`, `lock`, `rotated`, `shifted`, `gap`, `far`, `axis_diameter`, `arc_length`, `arc_angle`, `even`, `middle_line`, `along`. A `distance` can also have two circles or arcs with a common center (position 0): it is the difference of the radii. `rotated` connects a copy of a round pattern to its initial curve: `a` is the curve, `b` the copy, `c` the center and `value` the angle. Only `sketch.polar` makes it. `shifted` connects a copy of a line pattern to its initial curve: `a` is the curve, `b` the copy, `c` the guide line and `value` the number of steps. Only `sketch.linear` makes it.

`gap` and `far` measure from the nearest and the farthest edge of a circle or an arc (position 0). The other element is a point, a line or a circle. If one circle is in the other, they are the smallest and the largest wall between them. Use `distance` for two circles with a common center. `axis_diameter` is two times the distance between a point and a line. `arc_length` and `arc_angle` (degrees, less than 360) have one arc. The core changes the sequence of `a` and `b` if necessary. `middle_line` makes line `b` the middle line of the lines `a` and `c`. `along` holds point `a` at the part `value` of the length of curve `b` (0 is the start, 1 is the end): only `sketch.divide` makes it. `even` makes the distance from `a` to `b` equal to the distance from `b` to `c`: three points, or the line `b` between two points or parallel lines. A new value does not move an element to the other side.

If two curves (position 0) have a common end, `tangent` uses that end. The `coincident` constraint stays. A spline accepts `tangent` only at its start or end (positions 1 and 2), or as a curve with a common end. The other element is an end of a curve, a line, a circle or an arc. `point_on` accepts a spline as `b`.

An ellipse has three points: 1 is the end of the first axis, 2 is the end of the second axis, 3 is the center. After a Trim, the part of the ellipse also has 10 (its start) and 11 (its end). To give it a size, use `distance` between 3 and 1, or 3 and 2. Each axis can be the long one. An ellipse accepts `point_on`, `tangent` (a line, or the end of a curve) and `equal` (two ellipses). `sketch.trim` can remove a full ellipse, but not a part of it.

A text is a construction line, the base line, with closed outlines. The core has no fonts: the interface sends the shape of the letters. `outline` is an Array of contours. A contour is an Array of pieces. The first piece is the start point `[x, y]`. Each subsequent piece is `[x, y]` for a line, or `[cx, cy, x, y]` for a quadratic curve with the control point `c`. The core closes the contour. The units come from the base line: (0, 0) is its start, (1, 0) is its end, and y goes to the left of the line. Thus all constraints of a line operate on a text. A `distance` on the base line sets its size. `sketch.trim` removes the full text. `sketch.offset` and `sketch.fillet` do not use it.

Snap kinds (add the numbers to make `mask`): 1 point, 2 middle, 4 center, 8 quadrant, 16 intersection, 32 tangent, 64 perpendicular, 128 on curve, 256 grid.

### Sketch planes

`sketch.begin` can also make these planes. `offset` operates with all of them.

- **Around an axis:** `plane`, `angle` (expr) and `axis` ("X" or "Y", an axis of the plane).
- **Around an edge:** `body`, `edge`, `angle`, and `face` or `plane`. The edge must be straight and parallel to the face or the plane. The new plane goes through the edge. A positive angle lifts the plane from the material of the face.
- **Between two faces:** `body`, `face`, `face2`, and optionally `body2` for the second face. The faces must be flat and parallel. The plane is in the middle, and its normal is that of `face`.
- **On a round face:** `body` and `face` (a cylinder, a round hole or a cone), and `angle` (expr, degrees around the axis). The normal points out of the material. The origin is at the middle of the face. With `at` ([x, y, z], a position on the face), the origin is at the height of this position, and the core calculates `angle` if it is not there.
- **Across a line:** `body` and `across` (an edge), or `across_sketch` and `across` (the id of a curve of an earlier sketch). `end` is 1 (start) or 2 (end). Without `end`, the core uses the end that is nearest to `at`, or the start. The normal points into the line.
- **Through three points:** `points`, an Array of three `[x, y, z]`. The first point is the origin. The second point gives the X direction. With `body`, the core uses the nearest corner of the body for each point, and the plane follows the solid.

`feature.edit` changes `angle`, `axis` and `offset`. All planes from a solid follow this solid. In the state, `plane_kind` is `middle`, `tangent` or `across` for the three new types.

**Show the plane first.** `sketch.preview_plane` has the fields of `sketch.begin` and changes nothing. With `sketch`, it shows the result of `sketch.set_plane`. It returns `origin`, `normal` and `xdir`. For a round face it also returns `angle`, and for a line `end`. Send these two to `sketch.begin`, together with the same `at`.

**Change the plane.** `sketch.set_plane` keeps the curves, the constraints and the names. A new plane removes the old distance, angle, `turn` and `over`. `turn` turns the sketch about its origin, and `over` turns it over. The numbers of the faces and the edges are for the solid that the app shows. Use `feature.show_before` with the sketch first. Without it, the core finds the same face on the solid before the sketch. If that solid does not have the face, the core gives an error.

**Copy a sketch.** `sketch.begin` with `copy` (a sketch) makes a finished copy on the plane, and does not open it. With `follow: true`, the copy gets each change of the first sketch. Its feature in the state then has `follows`. A copy has no named sizes, and its model edges stay at their position.

### Feature commands

| `cmd` | Fields | Result |
|---|---|---|
| `feature.add` | `type` and the fields below | `feature` |
| `feature.edit` | `feature` and the fields to change | `edges` and `faces` are numbers on the solid before the feature (see `feature.show_before`). |
| `feature.show_before` | `feature`, or 0 | `body`, `edges` or `faces` (the numbers that the feature uses now), `path_edges` and `path_body` for a path of edges, and `lost` (how many of them the core did not find). See "Change the edges of a feature". |
| `fill.preview` | `feature` (a `fill`), or `face` with `body`, or `sketch` with `areas`; and the fields `shape`, `size`, `wall`, `border`, `partial`, `length`, `angle` | `count` (the number of shapes), `lines` (for each outline an Array of positions) and `error` (why a pattern is not possible, or `""`). It needs much less time than the feature. This command does not change the part. |
| `pipe.line` | `feature` (a pipe) or `points`, `bend`, `smooth` | `points`: for each point `p` (the position) and `on` (`""`, `corner` or `center`). `line`: the positions of the line for the display. `error`: why a pipe is not possible through these points, or `""`. This command does not change the part. If all points are positions, it does not wait for the calculation. |
| `feature.handle` | `feature`, `side` (optional) | `origin`, `direction` (a unit vector), `value` in mm, and `field` (`length`, `radius` or `distance`). It gives the arrow that changes a pad, a pocket, a fillet, a chamfer or a `move_faces`. If a chamfer has two sizes or an angle, the arrow is on the face that has this size. `side` = 2 then gives the arrow for `radius2`. A symmetric pad extends half of `value` in each direction. `scale` is 1, or smaller or larger if a later `scale` changed the solid: a movement of `d` mm in the model changes the value by `scale * d`. With `side` = 2, it gives the arrow for the second direction, and `field` is `length2`. The `value` is 0 if the feature has no second length. For a gear with `mate`, `field` is `around` and `value` is an angle: `center` and `axis` give the circle, and `direction` is the tangent. Other features give an error, also a feature with `through` or `to_face`. |
| `history.marker` | `feature` (the last visible feature), or 0 for the end | See "The marker in the history". |
| `solid.set` | `body`, and the fields to change: `name`, `color` (`"#rrggbb"`), `hidden` (bool), `material` (a name), `density` (in g/cm³, 0 to 100), `print_face` (a flat face), `frame` (bool: a construction solid) | See "The look and the print side of a solid". "" or 0 removes a value. |
| `print_sides` | `body` | `faces`: the flat faces on which the solid can stand, the largest one first. For each direction, there is one face. `down`: the face of them that points down in the model, or 0. |
| `solid.delete` | `body` | Deletes a solid. The other solids do not change. If the features of the solid change no other solid, they go away, and the result has `features` (their ids). If not, the core adds a `remove` at the end of the history, and the result has `feature`. |
| `solid.show` | `body` (optional) | Shows all solids. With `body`, it shows only this solid and hides the others. |
| `import.zero` | `feature`, and optional: `body` and `face` (flat) | Changes `at` of an import: its middle goes on the Z axis, and its lowest point on the XY plane. With a face, it also changes `rx`, `ry` and `rz`, so that this face is at the bottom. Later movements stay. |
| `import.reload` | `feature`, `path` | Reads the file of an import again. The later features stay. An inserted part also keeps each value of `set` whose name is still in the file. |
| `scan.set` | `file` (a name without a folder, or "" to remove the link), `unit` (text), `origin` (three numbers, optional) | Keeps the link to a scan in the part. The core does not read the scan. This is one undo step. |
| `sculpture.set` | `sculpture` (id, not for a new one), `data` (Base64 text) or `data_file` (the path of a file with this text), `name`, `color`, `hidden`, `how` ("", "add", "cut" or "common"), `replaces` (Array of bodies), `format` (the format of `data`: 1 without this field), `live` | Adds or changes a sculpture. A new one must have `data`. The result has `sculpture` (the id) and `stamp`. The core does not read the data, and a sculpture has no effect on the solids. If `format` is 2, the part file gets version 9. With 3 or more, it gets version 14. Thus an older app does not open it. |
| `sculpture.get` | `sculpture`, `path` (optional) | `data` of the sculpture. With `path`, the text goes to this file, and not in the result. This command does not change the part. |
| `sculpture.delete` | `sculpture` | Deletes the sculpture |
| `picture.set` | `data` (the bytes of a JPG or WebP file as Base64 text, maximum 16 MB), `x` and `y` (the center), `width`, `height`, `angle` (degrees), `strength` (0.05 to 1), `hidden`, `camera`, `sizes`, `sketch` | Adds or changes the picture on the plane of a sketch. Only a new picture must have `data`. Without `sketch`, this and the next commands use the open sketch. A sketch has one picture or none. |
| `picture.fit` | `how`, `a` and `b` (two points on the plane), `distance` (only for "size") | "size": the distance from `a` to `b` becomes `distance`, and `a` stays. "move": the point at `a` goes to `b`. "level": the line from `a` to `b` becomes horizontal or vertical. |
| `picture.copy` | `distance` (expr), `sketch` | Makes a new sketch on a parallel plane with the same picture, and does not open it. A positive distance goes to the side from which the user sees the sketch. Gives `sketch`, and `scaled`: true if the picture has a camera. |
| `picture.get` | | `data` of the picture. This command does not change the part. |
| `picture.delete` | | Deletes the picture |
| `face.handle` | `body`, `face` | The arrow that pulls a face. See "Pull a face". |
| `feature.delete` | `feature`, `with_dependents` | Without `with_dependents`, the command fails if other features use this feature. |
| `feature.rename` | `feature`, `name` | |
| `feature.suppress` | `feature`, `on` | |
| `feature.move` | `feature`, `before` (feature id, or 0 for the end) | Changes the position in the history. A sketch must stay after the solids of its copied model edges. |

`camera` is the position of the camera above the picture: [x, y, distance]. `x` and `y` go from the center along the sides of the picture. The unit of the three values is the width of the picture. Thus they stay correct when the picture moves, turns or gets a different size. A distance of 0 means that the position is not known. New `data` without `camera` removes the old position. `sizes` is the list of the sizes that the user measures: `at` ([x, y, x, y]: two points from the center, x in widths and y in heights of the picture), and optionally `circle`, `real` (the real size in mm) and `use` (the scale uses it). The core only keeps the list. New `data` without `sizes`, and `picture.copy`, remove it.

If the position is known, `picture.copy`, and `feature.edit` with `offset`, change the size of the picture for the new height of the plane.

| `type` | Fields |
|---|---|
| `pad`, `pocket` | `sketch`, `length`, `reversed`, `symmetric`, `through` (pocket). As an alternative to `length`: `to_body` and `to_face` (see "Up to a face"), or `to_next`. For a different start: `begin`, `begin_face` and `begin_body`, or `begin_datum`. For the second direction: `length2`, `through2`, `to_body2` and `to_face2` (see "Two directions"). |
| `revolve`, `groove` | `sketch`, `axis` (Ref of a line in the sketch, or -1, -2), `angle` (360 if you do not give it), `reversed`, `angle2` (optional: an angle in the opposite direction; the two angles together are 360 or less) |
| `pad`, `pocket` as a wall | Also `thin` (expr) and `thin_side` (`both`, `one` or `other`; `both` if you do not give it). `one` is to the left of the line. The sketch can have open ends, and all its lines become walls. `areas` does not operate with it. `thin` = "" makes a full shape again. |
| `pad`, `pocket` with inclined sides | Also `taper` (expr, degrees from -80 to 80). See "Inclined sides". |
| `rib` | `sketch` with one open line, `thickness`, `thin_side`, `reversed`. The rib goes along the sketch plane to the nearest faces of the solid. The core selects the direction in which the rib stops. If the two directions are possible, it uses the smaller rib, and `reversed` gives the other one. |
| `hole` | `sketch`, `diameter`, `length` or `through`, `head_diameter` and `head_depth` (optional), `countersink`. A countersink without `head_depth` has an angle of 90 degrees. As an alternative to the diameters: `screw` (`M2`, `M2.5`, `M3`, `M4`, `M5`, `M6`, `M8` or `M10`), `fit` (`fine`, `normal`, `coarse`, `thread` or `insert`; `normal` if you do not give it) and `head` (`none`, `counterbore` or `countersink`). The core then takes the diameters from [a table](research/SCREW_SIZES.md). `screw` removes the diameters, and `diameter` removes the screw. One hole at each point or circle center of the sketch. The core ignores construction circles and guide points, but it uses a copied corner. For `nut` and `insert`, see "Nuts and inserts". |
| `sweep` | `sketch`, and `path` (a second sketch or a `pipe`) or `path_edges` with `path_body` (see "A path of edges"). Optionally `twist`, `scale_end` and `orientation` (see "The movement of the shape"). There is an error if the path turns too tightly for the shape. |
| `screws` | `sketch`. Optionally `screw`, `fit`, `head`, `end`, `insert`, `insert_diameter`, `depth`, `length`, `nut_gap`, `nut_angle`, `body`, `last`, `model` and `reversed`. See "Screw connection". |
| `screw_post` | `sketch`, `height`. Optionally `screw`, `post_fit`, `post`, `post_depth`, `foot`, `nut_angle` and `reversed`. See "Posts for screws". |
| `fill` | `faces` (one flat face, cylinder, round hole or cone) with `body`, or `sketch` (also with `areas`), `shape`, `size`, `wall`, `border`, `depth` or `through`, `partial`, `length`, `angle`, `reversed`. See "A pattern that fills a face". |
| `wrap` | `sketch` (also with `areas`), `faces` (one cylinder, round hole or cone) with `body`, `height`, `op` (`add` or `cut`). See "A sketch on a round face". |
| `pipe` | `points`, `diameter`, `wall` (optional; without it, the pipe has no hole), `bend` (optional: the radius of the corners), `smooth` (optional), `sketch` (optional: a closed sketch as the section, in place of `diameter` and `wall`). See "A pipe through points". |
| `loft` | `sketches` (Array of two or more sketch ids, in sequence), `smooth`, `closed`. The older form `sketch`, `sketch2` also works. See "Loft". |
| `helix` | `sketch` (the profile), `axis` (as for `revolve`), `pitch`, `turns` or `height`, `left`, `reversed`. It moves the profile along a helix around the axis, for example for a spring. At most 100 turns. The turns must not touch. |
| `box` | `plane`, `x`, `y`, `z`, `at`, `down` |
| `cylinder` | `plane`, `radius`, `height`, `at`, `down` |
| `sphere` | `radius`, `at` |
| `cone` | `plane`, `radius`, `radius2`, `height`, `at`, `down` |
| `torus` | `plane`, `radius`, `radius2`, `at` |
| `grid_box` | `plane`, `at`, `kind`, `columns`, `rows`, `units`, and optionally the sizes in "Grid boxes" |
| `gear` | `plane`, `at`, `down`, `module`, `teeth`, `height`, and optionally `pressure`, `backlash`, `angle`, `internal`, `bore`, `rim`. Or `mate`, `teeth` and `around`, for a gear that turns with a different gear. See "Gears". |
| `mesh` | `mesh` (Dictionary), and optionally `smooth` (0 to 3). `op` can also be `replace`. See "Meshes". |
| `import` | `scale`, `rx`, `ry`, `rz` (degrees), `at`. Only the command `import` can make this feature. `feature.edit` can change it. An inserted part also has `set`. |
| `boolean` | `op` (`add`, `cut` or `intersect`), `body`, `body2`, `keep` (true: do not remove `body2`). Only for `cut`: `clearance` (the gap around `body2`, on all sides, 0 or more) and `exit` (`x`, `y`, `z`, `-x`, `-y` or `-z`: the space continues in this direction out of `body`; "" removes it) |
| `fillet` | `body`, `edges` (Array of edge numbers), `radius`. With `radius2`, the radius changes smoothly from `radius` at the first end to `radius2` at the other end. Edges that continue smoothly are one chain with two ends. A closed ring gives an error. The first end is the lower one, then the front one, then the left one. `flip` (bool) exchanges the ends. "" removes `radius2`. `feature.handle` gives each end, with `side` = 2 for `radius2`. If it is too large, the error of a `fillet`, or of a `chamfer` with one size, tells the largest size that works. |
| `chamfer` | `body`, `edges`, `radius`. For two sizes, also `radius2`. For a size and an angle, also `angle` in degrees, from the first face. `flip` (bool) gives the first size to the other face. "" removes `radius2` or `angle`, and a new one replaces the other. The core selects the first face: the face that most of the edges share, then a flat face, then the face that points up. `feature.handle` gives the direction into the first face, and with `side` = 2 the direction into the second face. |
| `datum` | `kind` (`plane`, `axis` or `point`), `from`. See "Construction objects". |
| `shell` | `body`, `faces`, `thickness` |
| `thread` | `body`, `faces` (cylinders or round holes), `pitch`, `length` (optional), `left`, `reversed`, `clearance` (optional: the gap). See "Threads". |
| `bolt`, `nut` | `plane`, `at`, `down`, `diameter`, for a bolt also `length` (without the head), and optionally `pitch`, `width`, `height`, `clearance`, `head` (`hexagon` or `round`), `chamfer` (default true), `left`. See "Bolts and nuts". |
| `draft` | `body`, `faces`, `angle` (0.01 to 60, or negative), `neutral_face` (a flat face number, or 0). It tilts flat faces, cylinders and cones. The section at the neutral face stays the same. With 0, this is the bottom of the solid. A positive angle makes the solid narrower away from the neutral face. |
| `remove_faces` | `body`, `faces`. It removes the faces and closes the solid with the adjacent faces. See "Change a solid without sizes". |
| `move_faces` | `body`, `faces`, and `distance` or `radius`. See "Change a solid without sizes". |
| `mirror` | `source` (feature id, or 0 for the full body), `plane`, or `plane_sketch` (a sketch that gives the plane), or `plane_body` and `plane_face` (a flat face). With `plane_face2` (and optionally `plane_body2`), it uses the plane in the middle of the two faces. |
| `polar` | `source`, `axis` ("X", "Y", "Z"), or `axis_body` with `axis_edge` or `axis_face` (see below), `count`, `angle` |
| `linear` | `source`, `axis`, or `axis_body` with `axis_edge` or `axis_face`, `count`, `step`. For rows and columns, see [Line pattern](#line-pattern) |
| `path_pattern` | `source`, `path` (a sketch or a `pipe`) or `path_edges` with `path_body` (see "A path of edges"), `count`, `step` (optional), `reversed`, `keep_direction` (see below) |
| `point_pattern` | `source`, `sketch`, `base` (optional: the id of a point or a circle of the sketch). See "One copy at each point". |
| `copy` | `body`, and the same fields as `transform`. It makes a new solid. Its id is the id of the feature. The copy follows the changes of the first solid, but not the features after the copy. |
| `transform` | `body`, `dx`, `dy`, `dz` (mm), `rx`, `ry`, `rz` (degrees). A field that is not there is 0. The solid turns about the centre of its box: around X, then Y, then Z. Then it moves. |
| `place` | `body` (this solid moves), `to_body`, `pairs`, and optionally `distance`, `angle`, `x`, `y`. See "A solid on a solid". |
| `scale` | `body`, and `factor` or `x`, `y`, `z` (0.001 to 1000). Optionally `fixed` and `corner`. See "Change the scale". |
| `remove` | `body`. The solid is not there after this step. |
| `split` | `body`, and one of these: `plane`, `plane_sketch`, `plane_body` with `plane_face` (and optionally `plane_face2`, as in `mirror`), or `sketch`. Optionally `distance` and `keep`. See "Divide a solid". |
| `lid` | `plane_body` with `plane_face`: the flat face around the opening, or the top of a closed solid. Optionally `kind`, `thickness`, `lip`, `lip_width`, `lip_gap`, `snap` and `distance`. For screws: `screw`, `post_fit`, `head`, `post`, `post_depth` and `places`. For clips: `clip_width`, `clip_length`, `clip_thickness`, `clip_hook`, `clip_hidden` and `places`. See "A lid". |
| `hinge` | `body` and `edges` (one straight edge beside an edge of a different solid). Optionally `diameter`, `clearance`, `border`, `count` and `touch`. See "A printed hinge". |
| `pins` | `split` (the id of the split), `places` ("auto" or a list of `[x, y]` in mm on the cut face). Optionally `shape`, `on`, `pin_size`, `pin_depth`, `pin_gap` and `pin_angle`. See "Pins between two sides". |

All sizes are `expr` texts. `at` is `[x, y, z]`. Each one is a number or an `expr` text. With `down` (true), the shape goes from `at` in the opposite direction of the plane normal. Use it for a cut in a top face: a larger height makes the cut deeper. The first `radius` of a cone stays at `at`.
`op` is `new`, `add`, `cut` or `intersect`. All solid features accept `op` and `body`.

#### A path of edges

`path_edges` is an Array of edge numbers of the solid `path_body`, in each sequence. The edges must make one line without branches. The line can be closed, and it can be not flat. Use `edge_group` to find the edges that continue smoothly. The path follows the solid when a size changes. `path` removes the edges, and `path_edges` removes the sketch. In the state, `path_count` is the number of edges. `feature.show_before` gives `path_edges` and `path_body`. A path that is not flat turns the copies of `path_pattern` only as much as the path turns.

#### A pattern that fills a face

A `fill` puts equal shapes in a flat area or on a round face, and cuts them from the solid. These are its fields:

- `shape`: `honeycomb` (if you do not give it), `round`, `slot`, `diamond` or `grip`. A `grip` is a diamond with a narrow end. Its sides are at 45 degrees, but the end is not smaller than 20 % of the size.
- `size` (expr): the distance between two parallel sides of a honeycomb cell or a diamond, the diameter of a round hole, or the width of a slot. `length` (expr) is the full length of a slot. Without it, the length is 4 times the width.
- `wall` (expr): the material between two shapes. `border` (expr, 0 if you do not give it): the distance from the edge of the area and from its holes.
- `partial` (true): the pattern also uses the parts of the shapes at the border. It does not use a part that is smaller than 10 % of the shape. Without `partial`, it uses only full shapes.
- `depth` (expr) or `through` (true). A negative `depth` makes raised shapes. `depth` removes `through`, and `through` removes `depth`.
- `angle` (expr, degrees): the turn of the pattern. Its middle is the middle of the area.
- `reversed` (true): only for a `sketch`. The cut goes in the direction of the normal.

On a face that goes fully around, the last shape fits to the first one. For this, the core turns the pattern a little and makes the walls a little thicker. `through` cuts through the wall of a tube, but not through the opposite side. On a cone, the sizes are exact at the middle of the face.

`faces` removes `sketch`, and `sketch` removes `faces`. A `fill` has no `op`. The maximum is 3000 shapes. In the state, `shapes` is the number of shapes.

#### A sketch on a round face

A `wrap` bends the closed shapes of a sketch around a round face, for example a text on a knob. Each length along and around the face is the same as in the sketch. On a cone, the length around the face is correct at the middle of the shape. The sides are at 90 degrees to the face.

- `height` (expr) is the size of the raised shape, or the depth with `op` = `cut`. It is always more than zero.
- The plane of the sketch is beside the face, for example from `sketch.begin` with a round face. Without `faces`, the core uses the round face of this sketch.
- The shape must be shorter than the way around the face.

#### A pipe through points

`points` is an Array of 2 to 200 items. Each item is one of these:

- `[x, y, z]` or `{"at": [x, y, z]}`: a position. Each value is a number or an `expr` text.
- `{"corner": [x, y, z], "body": int}`: the corner of the solid at this position. The point follows the corner.
- `{"center": [x, y, z], "body": int}` or `{"edge": int, "body": int}`: the center of a round edge. The point follows the edge.
- `{"keep": int}`: only for `feature.edit`. The point of the pipe with this number, from 0, does not change. Thus an edit does not lose an expression or a connection to a solid.

Without `smooth`, the pipe has straight parts. `bend` makes the corners round and must be more than half of the diameter. Without `bend`, the corners are sharp. With `smooth`, one curve goes through all points, and `bend` has no effect. The error text gives the number of an incorrect point, from 1.
With `sketch`, the origin of the sketch goes to the start of the path, and its Y direction points up. If the path starts vertically, the Y direction of the sketch points to the Y axis.
In the state, `points` has for each point its three values, `"corner"` or `"center"`. Use `pipe.line` to get the positions. `path` of a `sweep` or a `path_pattern` can be the id of a pipe. They then use the line of the pipe.

#### The movement of the shape

These fields of `sweep` are optional. An empty text removes `twist` and `scale_end`.

- `twist` (degrees): the shape turns around the path. The full angle is at the end. A path with a corner cannot have a twist. On a closed path, the twist must be a full turn, for example 360.
- `scale_end` (0.01 to 100): the size at the end, if the size at the start is 1. The path does not change its position. Thus also the distance between the shape and the path changes. Not for a closed path. A path with a corner can have it only with `fixed`.
- `orientation`: `path` (the shape turns with the path, the usual case), `fixed` (the shape keeps its direction) or `upright` (the shape turns only around the Z axis). `fixed` is not for a closed path, or for a path that goes to the side of the shape. `upright` is not for a path that goes vertically. Only `path` can have a twist.

The start of the path is the end that is nearest to the shape.

#### Meshes

The feature `mesh` makes a solid from points and flat faces that the user edits. `mesh` has these fields:

- `points`: an Array of `[x, y, z]`, or an Array of numbers with 3 numbers for each point
- `sizes`: the number of corners of each face
- `corners`: the point numbers of all faces, one face after the other. The first point is 0. The corners of a face go counterclockwise when you look at it from the outside.
- `sharp` (optional): pairs of point numbers. These edges stay sharp when the surface is smooth.

`smooth` divides each face and makes the surface round (Catmull-Clark). Each level has 4 times more faces. The mesh must be closed. If not, the feature gets an error that tells the problem, and the core keeps the mesh. The solid can have a maximum of 20 000 triangles. It is an exact solid with flat faces, so all later features can use it.
With `op` = `replace`, the mesh takes the place of the solid `body`. If the user stops the feature, the first solid comes back. To change a mesh, send `feature.edit` with a new `mesh`. The node `VrMesh` has the tools. See [MESH_EDITING.md](MESH_EDITING.md).

#### Join or new solids

`mirror`, `polar`, `linear`, `path_pattern` and `point_pattern` join the copies to the same solid. With `op` = `new`, the copies make a new solid, and its id is the id of the feature. Copies that do not touch stay separate pieces of this one body. If all sources are cuts, there is an error. To join again, set `op` to `add`.

#### Joints

A joint moves one solid (`body`) on a different one (`to`). The movement is only for the view: the core does not keep the angles, and the solids, the measurements and the exports stay at the normal positions. The interface sends its values with `joint.move` and gets the positions. Each solid has one joint or none, and the core refuses a closed chain. The axis follows the solid `on` when the part changes. If the solid of a joint does not exist, the joint is not in the state. With `gear`, the value of the second joint is `ratio` times the value of this joint. The value is the angle in degrees, or the distance in mm for a `slide`. All joints stay in their limits, also those that turn together. `touch` uses the triangles of the display and its own thread, which always takes the newest positions. It ignores a depth of less than 0.05 mm, and solids that do not move in relation to each other.

#### The print plate

`plate` in the state has the places: the id of a solid or a sculpture, and a list of `[x, y, angle]` with one item for each copy. `x` and `y` are the centre of the box around the turned object, in mm from the front left corner of the plate. The angle is in degrees. The places are only for the files STL, 3MF and OBJ, and the model does not move. They are in the part file, and each change is an undo step. `export` uses them only with `"plate": true`. An object without a place then goes to the right of the others. An object with an empty list is not in the file. The size of the printer is a setting of the interface, not of the part.

#### The look and the print side of a solid

The core only stores `material` and `density`. The weight in grams is `volume * density / 1000`. `solid.set` and `solid.show` do not change the shape. The core does not hide a solid: the interface reads `hidden` from the state. A hidden solid stays in all exports. The files 3MF, GLB and STEP contain the names and the colors. The file OBJ contains the names.
`print_face` is the face that goes on the printer. The core keeps the face when a size changes or the solid moves. The files STL, 3MF and OBJ then have this face at Z = 0, and the face points down. The model does not move. If the export contains two solids or more, they are in a line with 5 mm between them. With `plate`, they are at their places on the print plate. If the face is gone, `print_face` is 0 in the state, and these exports give an error.

#### Gears

`gear` makes a gear. All values except `internal` and `herringbone` are `expr` texts.

- `module` (mm) and `teeth` (6 to 400) give the pitch diameter: `module` x `teeth`. Two gears turn together if they have the same `module` and `pressure`. The distance between their centers is half of the sum of the two pitch diameters. For an internal gear, it is half of the difference.
- `pressure` (degrees, default 20, 10 to 35) is the pressure angle.
- `backlash` (mm, default 0) makes each tooth thinner at the pitch circle. A printed gear needs some, for example 0.1 to 0.2 mm.
- `internal` (true): the teeth are inside a ring. `rim` (mm) is the width of the ring outside the teeth. The default is 2.5 modules. The gear inside must have at least 8 teeth less than the ring.
- `bore` (mm): the diameter of a hole in the middle of an external gear.
- `angle` (degrees): the direction of the middle of a tooth, from the X axis.
- `helix` (degrees, default 0, -45 to 45): the slant of the teeth at the pitch circle. A positive value makes a right-hand gear. `module`, `pressure` and `backlash` are then measured across the teeth. Thus the pitch diameter is `module` x `teeth` / cos(`helix`).
- `herringbone` (true): the upper half has the opposite slant.
- `rack` (true): a straight bar with 2 to 400 teeth. Its pitch line goes through `at` in the direction `angle`, and the teeth point to the left of it. The middle of the bar is at `at`. `rim` (default 2.5 modules) is the height of the bar below the teeth. `bore` is not used.
- `bevel` (a number of teeth) makes a bevel gear for a second gear with this number of teeth. `shaft` (degrees, default 90, 20 to 160) is the angle between the two axes. `height` is then the length of the teeth along the pitch cone, and `module` is the size at the outer end. The teeth are straight. `at` is the center of the flat bottom.

An empty text removes an optional value. In the state, `pitch_diameter`, `tip_diameter` and `root_diameter` (mm) show the result. For a rack, `length` shows it. 
With `mate` (the id of a gear before this one), the gear is on a circle around that gear, and its teeth fit at each angle. `around` (degrees, default 0) is the angle on the circle, from the X axis of the first gear. `teeth` is necessary. `height` and `backlash` are optional: without them, the gear has the values of the first gear. `bore`, `rim` and `internal` are its own. `module`, `pressure`, `angle`, `helix`, `herringbone`, `plane`, `at` and `down` give an error, because they come from the first gear. An outer pair has opposite slants. Herringbone gears must have the same height. One of the two gears can be internal. With `rack`, the bar touches the pitch circle, and its teeth point to the first gear. A rack or a worm cannot be the first gear. With `worm` (true), it is a worm with `teeth` starts (1 to 12) and the length `height` (default 16 modules). The first gear must have slanted teeth. The axis of the worm is perpendicular to the axis of this gear, and the slant gives the diameter: `module` x `teeth` / sin(`helix`). If the first gear has `bevel`, the second one is its bevel gear, and `teeth` gives an error. The gear follows each change of the first gear. It also follows a `transform` or `place` of the first gear that is before it in the history. In the state, `distance` is the distance between the centers, and `usual` has the module and the other values of the first gear.

#### Grid boxes

A `grid_box` is a storage box for a Gridfinity plate. With `kind` = `plate`, it is the plate. The middle of the bottom is at `at`.

- `columns` and `rows` are the cells in X and Y (1), and `units` is the height of a box (3). They are whole numbers.
- `spaces_x` and `spaces_y` divide the box with walls (1). `wall` is the thickness (1.2 mm). `floor` is the thickness above the feet (2.25 mm). For a plate, the start value of `floor` is 0, so it is open at the bottom.
- `flat` (true) removes the edge at the top. Then no box fits on this box.
- `magnets` (true) makes four holes in each cell, with `magnet_diameter` (6.5 mm) and `magnet_depth` (2.4 mm). A plate then gets a floor.
- `grid` is the size of a cell (42 mm), and `unit` is the height of one unit (7 mm). Other values do not fit with Gridfinity parts.

An empty text gives the start value. The state has the real values in `usual` and the outside size in `outside`. The edge at the top adds 4.15 mm to the height.

#### One copy at each point

`point_pattern` uses the same points as `hole`: points, model points and the centers of circles, but not guide points. The first shape is at the point `base`, and each other point gets a copy. The copies do not turn. Without `base`, the core selects the first point and keeps its id. If a later change deletes this point, the feature shows "The point of the first shape is lost", and the copies do not move without a message. `feature.edit` with `base` corrects it. Two points at one position give one copy. The sketch must have 2 to 500 points.

#### The axis of a pattern

`axis_edge` is a straight edge or a round edge. `axis_face` is a cylinder, a cone or a different round face. The core finds the edge or the face again when the part changes, so the copies follow it. In `get_state()`, `axis_edge`, `axis_face` and `plane_face` are only `true`, because the number can change. For `feature.edit`, the numbers are those of the solid before the feature. `axis` or `plane` replaces the edge or the face.

#### Line pattern

- `count2` and `step2` (expr) make a second direction. The direction is at a right angle to the first one. `axis2`, `axis2_datum` (a construction axis), or `axis2_body` with `axis2_edge` or `axis2_face`, gives a different direction. `axis2` = "" goes back to the right angle. `count2` = "" removes the second direction.
- `both` and `both2` (bool) put copies on the two sides of the source. `count` is the full number. With an even number, the positive side has one copy more.
- `full` (bool): `step` and `step2` are the distance from the first copy to the last copy.

**Leave out copies.** `linear`, `polar` and `path_pattern` accept `skip`, a list of `[i, j]`. `i` is the number of steps from the source in the first direction, and `j` in the second direction. A round pattern and a path pattern use `j` = 0. The source `[0, 0]` stays. If `count` becomes smaller, the core keeps the numbers of copies that are not there. An empty list brings all copies back.

`feature.copies` gives the list of `copies`. It changes nothing. Each one has `index` (`[i, j]`), `at` (the middle of the copy) and `off` (true if it is left out).

#### Construction objects

A `datum` is a plane, an axis or a point to build on. It stays in the history and follows the part. It is never in a solid or an export.

`from` is an Array of 1 to 20 items. The core finds the rule from the types of the items. An item is one of these:

- `{"body", "face"}`, `{"body", "edge"}` or `{"body", "corner": [x, y, z]}`: an element of a solid. The numbers are for the solid that the app shows, or for the solid before the feature in `feature.edit`.
- `{"sketch", "geo", "pos"}`: a curve of a sketch, or its point `pos`. Without `geo`, it is the plane of the sketch.
- `{"datum": id}`: an earlier construction object. `{"plane": "XY"}` and `{"axis": "X"}`: a base plane and a base axis.
- `[x, y, z]`: a position. Each value is a number or an `expr` text.
- `{"keep": n}`: only for `feature.edit`. The item n, from 0, does not change.

"Line" below also means a base axis, a construction axis, and the axis of a round edge or a round face. "Plane" also means a flat face.

| Selection | `plane` | `axis` | `point` |
|---|---|---|---|
| Plane | the same plane | its normal | its middle |
| Plane and point | parallel, through the point | its normal at the point | the nearest position on the plane |
| Two planes | in the middle, or at half of the angle (2 results) | where they meet | |
| Three planes | | | where they meet |
| Line | across the line | the line | a position on the line, or the center of a circle |
| Line and plane | at `angle` through the line, tangent to its round face, or perpendicular to the plane | the line on the plane | where they meet |
| Line and point | through the two, across the line, or tangent to its round face | parallel, or perpendicular | the nearest position |
| Two lines | through them, between them, across their plane at half of the angle, or tangent to their round faces | between them, or at half of the angle | where they meet |
| Two points | in the middle, across their line | through them | between them |
| Two points and a plane | through the points, perpendicular to the plane | | |
| Point and two planes | perpendicular to the two planes | | |
| Three points | through them | | the center of their circle |
| Four points or more | with the smallest distances | | |
| Curve | across the curve | its tangent | a position on the curve |
| Curve and point | across the curve, nearest to the point | its tangent | the nearest position |
| Ball or free face, and point | tangent, nearest to the point | its normal | the nearest position |
| Ball and plane | tangent and parallel (2 results), or through the center | | |
| Line or curve, and a face that is not flat | | | where they meet |

Optional fields:

- `offset` (expr, mm): moves a plane along its normal. `feature.handle` gives the arrow for it.
- `angle` (expr, degrees): the angle of a plane about a line that is parallel to the selected plane.
- `along` (expr, 0 to 1, default 0.5): the position on a curve, or between the two items.
- `solution` (int): selects one of the results. `solutions` in the state gives how many there are.
- `reversed` (bool): turns the normal or the direction around.
- `move` (`[x, y, z]`, each an `expr`): a movement after all other fields.
- `hidden` (bool): only for the display.

In the state, the feature has `origin`, `normal` (the normal or the direction), `xdir`, `size` (of the selected element, or 0) and `solutions`. `from` has only the types of the items.

Other features use these objects:

| Field | Used by |
|---|---|
| `datum` | `sketch.begin`, `sketch.set_plane` and `sketch.preview_plane`. `offset`, `turn` and `over` operate. |
| `plane_sketch` | `mirror` and `split`: a construction plane, also with `distance` |
| `axis_datum` | `polar`, `linear`, `revolve`, `groove` and `helix`. For the last three, the axis must be in the plane of the sketch. |
| `to_datum`, `to_datum2` | `pad` and `pocket`, as `to_face` |
| `{"datum": id}` | a point of a `pipe` |
| `body: id`, `edge: 0` | `sketch.use`, and the hits of `sketch.snap`: a guide line or a guide point that follows the object |

**Construction solid.** `solid.set` with `frame: true` makes a solid only a help to build on. It is not in the exports, on the print plate, or in the tests for fit and thin walls. The core does not select it automatically for a feature. Its faces and edges stay available. `frame: false` makes it a usual solid again.

#### A solid on a solid

`place` moves `body` until its faces or axes agree with those of `to_body`. `pairs` has one to three items. Each item has `face` or `edge` of `body`, `to_face` or `to_edge` of `to_body`, and optionally `flip` (true). An item is two flat faces, or two axes. An axis comes from a round face, a round edge or a straight edge.

- The first pair, flat faces: the two faces look at each other, and their middles agree. `x` and `y` (mm) then move the solid along the face.
- The first pair, axes: the solid turns by the smallest angle. For two round edges, the centers also agree. If not, the solid does not move along the axis.
- The subsequent pairs use only the movement that stays free, by the smallest angle. A second axis at the same direction, for example a second hole, turns the solid. If a pair is not possible, the feature shows an error.
- `flip` turns a direction around. `flips` is an Array with one value for each pair. Use it in `feature.edit` to change the directions without a new selection.
- `distance` (mm) is along the normal of `to_face` or along the axis of the first pair. `angle` (degrees) turns the solid around the same line. If the pairs already give the angle, there is an error.
- An empty text removes `distance`, `angle`, `x` or `y`.

The solid follows when a size of one of the two solids changes. In the state, `pair_count` is the number of pairs. `rest` (mm) is there if the pairs do not agree fully, for example if the distance between the holes is different.

#### Change the scale

`scale` makes `body` larger or smaller. Each factor can be an expression. `factor` in `feature.edit` removes `x`, `y` and `z`, and one of these removes `factor`.

- `fixed` tells which point does not move: `"center"` (the centre of the box around the solid, the default), `"origin"` or `"corner"`. For a corner, send `corner` ([x, y, z]). The core uses the nearest corner of the solid before the scale, and finds it again after a change.
- With one factor, the shape stays exact, and references of later features follow it. `feature.handle` and `face.handle` give the correct `scale`.
- With different factors, flat faces stay flat, straight edges stay straight, and all other faces and edges become splines. `feature.handle` and `face.handle` give an error for the features before this scale.

#### Examine the fit

`fit.start` compares each two solids on its own thread. It does not change the part. Read `fit.state` some times in each second until `running` is false. A new `fit.start` stops the calculation before it. If the solids change, the result stays that of the old solids. Each item of `pairs` has `a` and `b` (the bodies), `kind`, `volume` in mm³, `gap` in mm, and `at` (a point in the overlap or in the smallest gap):

- `"overlap"`: the two solids have a common volume. Solids that only touch have no overlap.
- `"gap"`: the smallest distance is less than `gap`. It is 0 if the solids touch. The distance is exact for simple faces. For splines or a large number of faces, it comes from triangles, and the error is approximately 10 % of `gap`.
- `"unknown"`: OpenCASCADE cannot compare the two solids.

#### Find thin walls

`thin.start` examines each object on its own thread. It does not change the part. Use it in the same way as `fit.start`. Delete the files only after `running` is false. Each item of `objects` has `id`, `solid` (false for a file), `kind`, `wall` (the smallest wall in mm), `area` (mm² of the faces at thin walls, on the two sides), `at` (a point on a face at the smallest wall) and `n` (the direction out of the object at this point):

- `"thin"`: a wall is thinner than `limit`.
- `"good"`: no wall is thinner than `limit`.
- `"none"`: the object has no two faces that are opposite to each other.
- `"unknown"`: the calculation was not possible, for example because the file is damaged.

A wall is between two faces with an angle of 30 degrees or less between them. At a larger angle, the place is a sharp edge and not an error. The permitted error is 2 % of `limit`, because triangles are not exact on round faces. Thus a tube with a wall of 0.8 mm is good if `limit` is 0.8 mm.

#### A lid

`lid` makes a new solid, and its id is the id of the feature. `body` is the box. It is always the same as `plane_body`. The lid gets the color of the box.

- Without `distance`, the face must have an opening. The lid is a plate with the outline of the face and the `thickness`. An edge goes into each opening: `lip` is its height, `lip_width` its width, and `lip_gap` the distance to the wall on each side. An opening that is too small for the edge, for example the hole of a screw, gets no edge.
- With `distance`, a plane at this distance below the face divides the solid, and the top part becomes the lid. If the cut shows no hollow space, the two parts become hollow, and `thickness` is the wall. If `feature.add` has no `distance` and the face has no opening, the core sets a quarter of the height.
- `kind` is `edge` (the start value), `snap`, `screws` or `clips`. With `snap`, the edge has a ridge that goes into the wall by the size `snap`. The box gets a groove with the same gap.
- With `screws`, the box gets a post for each screw, from the plane of the lid down to the box. The lid gets a hole. `screw` is a name from `screw_sizes` (M3 is the start value). `post_fit` is the hole in the post: `thread` (the start value), `insert` (a heat-set insert) or `nut` (a slot for a nut, which opens to the middle of the box). `head` is `none` (on the lid, the start value), `counterbore` or `countersink`. `post` (the diameter) and `post_depth` (the depth of the hole) are optional expressions. Without them, the core calculates them from the table of the screws. A different `kind` removes all these fields.
- With `clips`, the lid gets arms that bend, each with a hook. The box gets an opening for each hook, and the edge has a space at each arm. `clip_width` (8 mm), `clip_thickness` (1.5 mm) and `clip_hook` (0.6 mm) are the sizes. `clip_hook` is the distance that the hook goes into the wall. Without `clip_length`, the arm has 12 mm, or less in a low box. With `clip_hidden`, the openings do not go through the wall.
- `places` is "auto" (the start value) or a list of 1 to 100 items `[x, y]` in mm, in the axes of the plane. With "auto", the core puts the screws near the corners of the largest opening, or four of them in a round opening. They follow a change of the box. In the state, `usual` has the values of `post` and `post_depth` that the core uses, and `screws` is the number of screws. `pins.info` with the id of the lid gives the plane, the opening and the places, also if a place gives an error.
- `places` also operates for clips. Each clip goes to the nearest straight wall that is long enough. With "auto", the clips are at two opposite walls, with one more clip for each 80 mm. The walls are those with the largest common length. Without opposite walls, each of three or more straight walls gets a clip. If a hole or a rib is at such a place, the clips move along the wall. If there is no good place, and no `clip_length`, the clips become shorter. In the state, `clips` is the number of clips, `usual` has the calculated `clip_length`, and `bend` is the largest stretch of the material in %.
- These conditions give an error for clips: no straight wall, or a wall that is too thin or not flat at the hook. A box that is too low. Something in the way of an arm that bends.
- These conditions give an error: a screw is not in an opening, or is too near to the outside or to a different screw. A post does not touch the box. The box or the lid is too thin for the screw.
- The start values are 2, 4, 1.5, 0.2 and 0.4 mm. The state has all sizes. These conditions give an error: the edge hits the box, the wall is too thin for the snap, or no opening has space for the edge.
- `feature.handle` gives the arrow of `distance`, or of `thickness` if there is no cut.
- An outline with lines and arcs needs less than 0.1 s on a PC. An ellipse or a spline needs 3 to 5 s, because the walls and the edge are almost parallel.
- The edge goes straight down. The core looks for parts of the box below it every 0.3 mm along its outline.

#### Divide a solid

`split` divides `body` into two solids. The front side becomes a new solid, and its id is the id of the feature. `body` keeps the back side. The new solid gets the color of `body`.

- `plane` ("XY", "XZ" or "YZ"), `plane_sketch` (the plane of a sketch), or a flat face (`plane_body`, `plane_face`): the front is on the side of the normal. `distance` (mm) moves the plane along the normal. `feature.handle` gives an arrow for it.
- `sketch`: closed shapes, or one connected line. The front is in the closed shapes, or to the left of the line. The ends of the line go straight on, so they can be in the solid.
- `keep` is `both` (default), `front` or `back`. If only one side stays, it keeps the id of `body`.

If the plane or the line does not divide the solid, the feature shows an error. `face_info` gives the feature that made the face, also before the split.

#### Pins between two sides

`pins` adds pins and holes to the two sides of a `split`. The split must have a plane or a flat face, and it must keep the two sides. The sides can move before or after the pins.

- `shape` is `round` (default), `square` or `dovetail`. A dovetail goes through the full solid, and its two sides go outward by 15 degrees. Thus it holds without glue, and the two sides slide together.
- `on` is the side with the pins: `back` (default) or `front`. The other side gets the holes. With `loose`, the two sides get holes, and the pins are a new solid. Its id is the id of the feature.
- `pin_size` is the diameter, the side of the square, or the small width of the dovetail. The start value is 5 mm. `pin_depth` is the length in one side (5 mm). `pin_gap` is the distance between the pin and the hole on each side (0.1 mm). Thus a pin of 5 mm has a hole of 5.2 mm. `pin_angle` turns the squares and the dovetails on the cut face (0 degrees). All four are expressions.
- `places` is in the axes of the plane. With "auto", the core selects two to four places that are far from each other, or one or two dovetails. Each one has a wall of a quarter of its size, and 1 mm or more. The places follow a change of the solid.

A pin that comes out of the solid, two pins that touch, and a cut face that is too small for "auto" give an error. `feature.edit` with `places` adds, moves and removes pins.

#### A printed hinge

`hinge` puts round parts on an edge. They belong to `body` and to the second solid in turn. The core finds the second solid (`body2`): its edge is parallel, and the distance is 1 mm or less.

- `diameter` is the diameter of the round parts (6 mm), and `clearance` is the gap around them and between them (0.3 mm).
- `border` is the distance from the two ends of the edge (0). `count` is the number of round parts. Without `count`, the core selects an odd number from 3 to 21. The state gives this number as `parts`.
- The core removes a layer with the thickness `clearance` from the second solid, where it touches the first one. With `touch` (true), this layer stays.

An edge with no free space beside it, an edge that is too short, and a hinge that divides a solid give an error.

#### A solid that moved

Later features and sketches on a face go with the solid when a `transform` or a `place` changes. A sketch that has no face stays at its place. `face_info` and `face.handle` give the feature that made the face, not the feature that moved it.

#### Inclined sides

`taper` is the angle between the sides of a pad or a pocket and the normal of the sketch. The shape at the sketch does not change.

- With a positive angle, the shape becomes smaller away from the sketch. A hole in the shape becomes larger. Thus the walls become thinner, as for a part that comes out of a mold. A negative angle does the opposite.
- With a second direction or `symmetric`, the shape becomes smaller in the two directions.
- It operates with all curves, text, `thin`, `areas`, `through` and an end at a face. A spline, an ellipse or a text gets sides from arcs. Their distance from the curve is 0.005 mm or less. Thus one spline can give more than one face.
- A small round corner can end in a point before the end of the pad. The sides next to it then meet in a sharp corner.
- If the sides touch before the end, the feature shows an error with the largest possible length.
- `taper` = "" or 0 makes straight sides again.

#### Loft

`sketches` gives all sections in sequence. To add, remove or move a section, send `feature.edit` with the full new Array. `get_state` gives `sketches` for each loft.

- The first or the last sketch can have only one point (and guide lines). The loft then ends in this point. The other sketches must have one closed shape without holes.
- Without `smooth`, the surfaces between two sketches are straight. With `smooth`, they are curves through all sketches.
- `closed` connects the last sketch to the first one. It needs three sketches or more. With `smooth`, there is no bend at the first sketch.
- If the number of shapes or holes is different, the error gives the name of the sketch.
- Each sketch can be in the loft only one time.

#### Closed shapes

Shapes in one sketch that overlap become one shape. A shape in a different shape is a hole. For a `loft`, all sketches must have the same number of shapes and holes.

#### Selected areas of a sketch

The curves of a sketch divide the plane into areas. Two circles that overlap give three areas, and a line across a box gives two. `sketch.areas` gives an Array `areas`. Each item has:

- `at`: a point `[x, y]` in the area
- `size`: the area in mm²
- `curves`: the ids of the curves around the area
- `triangles`: `[x1, y1, x2, y2, ...]`, three points for each triangle, for the display and the pointer
- `selected`: true if the feature in `feature` uses this area.

`lost` is true if the feature uses an area that is not there now. The command also operates with a sketch that has open ends.

`pad`, `pocket`, `revolve`, `groove`, `helix`, `sweep` and `fill` accept `areas`: an Array with one point `[x, y]` for each area. Use `at`. `feature.add` and `feature.edit` find the area at each point, and the core then keeps the area, not the point. An empty Array selects all shapes. A new `sketch` also removes the selection. Areas with a common line become one shape. In the state, `area_count` is the number of selected areas. If an area is gone after a change of the sketch, the feature shows an error.

#### Files of other programs

| End of the path | `export` | `import` | Contents |
|---|---|---|---|
| `step`, `stp` | yes | yes | Exact solids |
| `iges`, `igs` | yes | yes | Exact solids. For old programs. |
| `brep`, `brp` | yes | yes | Exact solids, for FreeCAD and OpenCASCADE |
| `3mf` | yes | yes | Triangles with a unit, one object for each solid |
| `stl`, `obj`, `ply` | yes | yes | Triangles. They have no unit, and the core uses millimetres. |
| `vrcad` | no (use `save`) | yes | The solids of a saved part, with its features and variables. See "Inserted parts". |
| `glb` | yes | no | Triangles for a viewer. The unit is the metre. |
| `svg` | no | yes | A drawing or a logo for a sketch. |
| `dxf` | yes | yes | The curves of one sketch. With `body` and `face`, the export has the outline and the holes of a flat face, and you see it from the outside. Lines, circles and arcs stay exact. Other curves become straight pieces that are at most 0.005 mm from the curve. |

`import` makes a feature of the type `import`. The command itself only makes sure that the file exists and that this build can read its type. The worker thread then reads the file, and a problem becomes the error of the feature. The document keeps the solid, so the original file is not necessary after that. All solids of a file are one body. The field `file` in the state has the name of the file, without the folder.

#### Inserted parts

`import` of a `.vrcad` file keeps the full saved part in the feature, but not its clay, pictures, scan and hidden solids. The command reads the file immediately, so an error in the file is the answer of the command.

- `set` gives variables of the saved part a different value in this insert: `{"cmd": "import", "path": "/…/plate.vrcad", "set": {"width": "2 * w"}}`. A value is an expression with the variables of the **open** part. `feature.edit` with `set` changes only the names that it contains. The text `""` gives the value of the saved part again.
- The variables of the saved part do not become variables of the open part. Equal names make no problem. `var.rename` also changes the expressions in `set`, and `var.delete` refuses a variable that they use.
- The state gives `part_vars` for the feature: a list of `{"name", "expr", "value", "changed"}`. `expr` is the expression of `set` if `changed` is true. If not, it is the expression in the saved part, with the variables of that part.
- Two inserts of one file can have different values. They use the data of the file one time in the memory.
- If a feature of the saved part has an error, the import has the error "Error in the inserted part, in <name of the feature>: <text>".
- An inserted part can contain inserted parts. The maximum is 5 levels. This also stops a part that contains itself.
- An import from version 0.10.0 or before has only the solid. It has no `part_vars`, and `set` gives an error. `import.reload` makes it an inserted part.

If a 3MF file mirrors a solid or a component, the core reverses its triangles. Thus closed empty spaces in the solid stay empty. The triangles of a mesh become a solid only if the mesh is closed. The maximum is 20,000 triangles. Triangles on one plane become one face. If a mesh has holes or too many triangles, the error tells it. A PLY file that has only points belongs to the [point cloud module](POINT_CLOUDS.md).

OBJ and PLY files can have faces with more than three corners. The core divides these faces into triangles that stay in the face, also if some corners go into the face.

`import` of a DXF file adds its curves to the open sketch. If no sketch is open, it makes a new sketch, and `plane` selects the plane. It reads lines, circles, arcs, ellipses, points, polylines, splines and blocks, and connects the ends that touch. It ignores the curves on the paper of a print layout, unless the model has no curves. A part of an ellipse becomes a spline. The largest difference is approximately 0.001 mm. The maximum is 500 curves. It ignores text, dimensions, hatches and pictures. If it cannot read other parts of the drawing, the result has `skipped`, their number.

`import` of an SVG file also adds its curves to the open sketch or to a new sketch. The center of the drawing is at the origin of the sketch. The size comes from `width`, `height` and `viewBox`. Without a unit, 96 units are one inch. It reads paths, rectangles, circles, ellipses, lines, polygons, copies (`use`), transformations and simple styles. It removes a rectangle that fills the page behind the drawing, and a second copy of the same shape. It ignores text and pictures, and counts them in `skipped`. With `shape` = true, the closed shapes become one object: a construction line with an `outline` and an empty `text`. The length of the line is the width of the drawing. The largest difference from the exact curve is 0.01 % of the size. Without `shape`, the result is lines, arcs and splines, with a maximum of 500.

A STEP, IGES or BREP file that is not complete gives an error. But OpenCASCADE can stop the app if a complete file has incorrect data. Thus the interface must save the part before it sends `import`.

#### Change the edges of a feature

`feature.show_before` shows the solids before a feature, and sends `model_changed`. All functions of the node then use these solids and their numbers. Send `feature.edit` with the full new list in `edges` (fillet, chamfer, `hinge`) or `faces` (shell, draft, thread, `remove_faces`, `move_faces`, `fill`, `wrap`). A draft also gives and accepts `neutral_face`. The core then shows the full model again. To stop without a change, send `feature.show_before` with 0. `undo`, `redo`, `new` and `load` also stop it. In this view, all other commands that change or export the part give an error. The view is not an undo step.

#### Change a solid without sizes

`remove_faces` and `move_faces` operate on each solid, also on an import.

- `remove_faces`: one face of a hole, a pocket or a letter is sufficient. Its border must be an inner border of the face around it. For other shapes and for a round edge, select all faces. If a different program wrote a round hole as two halves, one half is sufficient. If one face belongs to a thread, the feature removes the full thread. A face that touches a thread gives an error: remove the thread first. If the adjacent faces cannot close the solid, the feature has an error, and the solid does not change.
- `move_faces` with `distance`: each face moves out of the solid, or into it if the value is negative. The adjacent faces become longer or shorter. Round edges at the face move with it. A cylinder or a ball gets a larger or a smaller radius. 0 is permitted and changes nothing.
- `move_faces` with `radius`: all selected faces must be cylinders, round holes or balls. They get this radius.
- `feature.edit` with `radius` removes `distance`, and the opposite.
- Some faces cannot move, for example a face that touches a chamfered hole and also a round edge. The feature then has an error, and the solid does not change.

If `face.handle` gives an error because no size moves the face, the interface can offer `move_faces`. Send `feature.add` with `distance` = 0 for a flat face, or with the present radius for a round face. Then get the arrow with `feature.handle`, and send `feature.edit` with `live` during the movement. After that, `face.handle` finds the new size itself.

#### Pull a face

`face.handle` finds the size that moves a flat face, a cylinder or a sphere. The result has `feature`, `origin`, `direction` (a unit vector), `value` (the present size), `expr` (its text), `scale`, `edit` and `field`. If the user pulls the face by `d` mm in `direction`, the new size is `value + scale * d`. To change it, send `edit` with the new size in `field`. Add `"live": true` during the movement. The size can be a field of the feature, a dimension in its sketch, or a variable. If `expr` contains a formula, the new size replaces it, so ask the user first. If no size moves the face, the command gives an error with the reason.

The largest size and the largest coordinate are 1,000,000 mm. A solid that is larger than 5 m gets less accurate triangles.

#### The marker in the history

The core calculates only the features up to the marker. `feature.add` and `sketch.begin` put the new feature at the marker, and the marker moves behind it. A new feature can use only features before the marker. An export contains only the visible part, because the file must agree with what the user sees. Save keeps all features and the marker. The marker is an undo step. If the user puts the marker on the last feature, it becomes 0. If the open sketch is after the marker, the core closes it. If you delete the feature of the marker, the marker moves to the feature before it.

#### Threads

A thread has the ISO shape with 60 degrees. On a cylinder, the radius of the cylinder is the outer radius of the thread. In a hole, the radius of the hole is the inner radius of the thread. Thus an M8 bolt has a cylinder of 8 mm, and its nut has a hole of 6.65 mm. Without `length`, the thread uses the full face. To remove `length`, send an empty text. The thread starts at the open end. If the two ends are open, it starts at the upper end. `reversed` starts at the other end. The thread stops before a head or the bottom of a hole. Each 10 turns need approximately 0.6 s on a PC, and more on the headset. With `clearance`, each surface of the thread moves into the material by this distance.

#### Bolts and nuts

`width` is the distance between two flat sides, or the diameter of a round head. `height` is that of the head or of the nut. Without `pitch`, `width` or `height`, the core uses [a table](research/SCREW_SIZES.md), and an empty text removes the value. In the state, `usual` has the values of `pitch`, `width` and `height` that the core uses. `clearance` is the gap of this thread only, so a bolt and its nut each get half of the full gap. The head is on the base plane.

#### More than one feature

`mirror` and the patterns accept `sources`, a list of feature ids, in place of `source`. The copies use the order of the history, so a hole also cuts the copies of its boss. The core changes a list with one id to `source`.

#### Pattern along a path

The source is the first copy, and `count` includes it. The path starts at the end that is nearest to the source. If the path is closed, it starts at the nearest point. `reversed` uses the other end or the other direction. Without `step`, the copies divide the full path. To remove `step`, send an empty text. If the path is too short for `count` and `step`, the feature shows an error. The copies turn with the path. With `keep_direction`, they do not turn.

#### The solid that changes

For all features that make a shape (also a box or a cylinder), `body` is optional. If you do not give it, the core selects the solid:

1. The solid of the face, if the sketch is on a face.
2. If not, the solid that the shape touches. If the shape touches more than one, the feature shows an error, and nothing changes. Then send `feature.edit` with `body`.
3. A shape that adds material and touches no solid becomes a part of the last solid.

The core keeps this selection while the shape touches that solid. It also makes the selection if `feature.edit` changes `op` from `new`.
For all other features, the core uses the last body if there is no `body`. It then keeps this body, also after a move in the history.
The state gives the body that the core selected in `body`.
A cut that removes no material shows an error.

#### Up to a face

`to_face` is the number of a face, and `to_body` is its body. The core finds the direction and the length, and the solid stops at the plane of the face. The face can be inclined. The core keeps the face, not its number, so the length stays correct when a size changes. `feature.edit` accepts the same two fields. To remove the face, give `length` or `through`. In the state, `to_face` is `true` for these features, and there is no `length`. `gap` is an `expr` for the distance that stays before the face, for example 0.2. A negative value goes into the face.

#### Nuts and inserts

A `hole` can have a pocket with six sides for a nut. All sizes are `expr` texts in mm, and "" removes a value:

- `nut`: `end` or `start` of the hole. "" removes the pocket. If the hole goes `through`, `end` is the point where it leaves the solid.
- `nut_width` (across the flat sides) and `nut_depth`: without them, the table of the `screw` gives the sizes. A hole without `screw` must have them.
- `nut_gap`: the gap for the printer on each side. It is 0.2 if you do not give it.
- `nut_angle`: one corner of the nut is in the direction X of the sketch. This angle in degrees turns it.
- `nut_offset`: the distance between the end (or the start) and the pocket. The pocket is then inside the solid.
- `nut_slot`: the length of a slot from the axis to the side, for example to push the nut in. It goes in the direction of `nut_angle`.

A hole with `nut` = `start` cannot have a `head`. With `fit` = `insert`, the hole is for a heat-set insert. `insert` is `long` (if you do not give it) or `short`. Without `length` and `through`, the hole is 1 mm deeper than the insert. `insert_diameter` replaces the diameter of the table. To change from `insert` to a different `fit`, also give `length` or `through`. The command `screw_sizes` gives `nut`, `nut_depth`, `insert`, `insert_outside`, `insert_short` and `insert_long` for each screw. A length of 0 means that the table has no such insert.

#### Posts for screws

`screw_post` makes one post at each point or circle center of the sketch, the same points as for `hole`. The post stands on the sketch plane, and `reversed` (true) puts it on the other side.

- `screw` (`M3` if you do not give it) and `post_fit` (`thread`, `insert` or `nut`) have the same values and the same table as a lid with screws.
- `post` is the diameter of the posts, and `post_depth` is the depth of the holes. Without them, the core calculates the values, and the state has them in `usual`. An empty text removes a value.
- Without `post_depth`, the hole is not deeper than the post. A low post gets a short insert. With `post_depth`, the hole can go into the solid below the post.
- `foot`: the post is wider by this distance at its bottom, on all sides. Its side has 45 degrees.
- The slot of a nut is open to the middle of all posts. `nut_angle` turns it, in degrees.

The holes also cut a wall that is in a post. Two posts that are too near to each other give an error. `op` can be `add` or `new`.

#### Up to a curved face

`to_face` and `to_face2` can also be a cylinder, a cone, a ball, a ring or a free face. The shape stops at the full surface, for example at the full cylinder of a round edge. If the surface is on the two sides of the sketch, `reversed` selects the side. `gap` is at a right angle to the surface. If the surface does not close the shape, the feature has an error.

#### Up to the next face

`to_next` (true) replaces `length`. `reversed` selects the side.

- A pad stops where it touches a solid. It can be a different solid than the one that the pad joins. Construction solids do not stop it.
- A pocket stops where its solid ends, for example at the inner side of a wall.
- A small object in the way does not stop the shape. The shape goes around it, to the face that closes the full shape.
- `gap` is along the direction of the pull.

#### The start of a pad or a pocket

Without these fields, the shape starts at the sketch. A new field replaces the one before. The length starts at the new place.

- `begin`: an `expr`, the distance from the sketch in the direction of the pull. A negative value goes to the other side.
- `begin_face` and `begin_body`: a flat face that is parallel to the sketch. In the state, `begin_face` is `true`.
- `begin_datum`: a construction plane that is parallel to the sketch.

`begin` = "" puts the start back at the sketch. A start is not possible together with `symmetric` or a second direction: the last one that you give stays.

#### Screw connection

`screws` makes the holes for screws that hold two or more solids together. There is one screw at each point or circle center of the sketch. The screws go against the normal of the sketch plane, and `reversed` (true) changes the direction.

- `screw` is `M3` if you do not give it. `fit` is `fine`, `normal` (default) or `coarse`, for the holes before the last solid.
- `head`: `none` (default, on the surface), `counterbore` or `countersink`.
- `end`: `thread` (default), `insert` or `nut`. The last solid gets this hole. A nut goes into a pocket on the far side.
- `body` is the first solid, and `last` is the last solid. Without them, the core finds the nearest solid and the solid behind it. A value of 0 removes the field. All solids between them also get holes.
- `depth`: the depth of the hole in the last solid. The default is 3 times the screw size, or the insert and 1 mm. If less than 1 mm of material stays, the hole goes through.
- `length`: the length of the screw. Without it, the core finds the usual length.
- `insert`, `insert_diameter`, `nut_gap` and `nut_angle` are the same as for `hole`.
- `model` (true): the feature also makes the screws and the nuts as a solid without threads. It is a construction solid, so exports do not include it.

The state has `usual`: `body`, `last`, `solids` (all solids with holes), `length` (0 if no usual length fits) and `thin` (true if the last solid is too thin for this screw). An empty text removes a size.

#### Two directions

A pad or a pocket can have a second end on the other side of the sketch. Give one of these fields:

- `length2`: an `expr`. A negative value moves the start away from the sketch. The two lengths together must be more than 0.
- `through2` (true): only for a pocket.
- `to_body2` and `to_face2`: a flat face, as in "Up to a face". `gap2` is its distance.

`reversed` turns the two directions over. A new field replaces the one before. `length2` = "" removes the second direction, and `symmetric` = true removes it too. In the state, `to_face2` is `true`.

### State

```
{
  "can_undo": bool, "can_redo": bool,
  "undo_name": string, "redo_name": string,  # What the next step changed, for example "Fillet 2" or "width = 40". Empty: there is no step.
  "active_sketch": int,                      # 0 if no sketch is open
  "marker": int,                             # the last visible feature, or 0 if all features are visible
  "solids": {"1": {"name", "color", "hidden", "print_face", "frame"}},   # only the solids and the fields that have a value. The key is the body.
  "plate": {"1": [[x, y, angle], ...]},   # the places on the print plate. Empty if the user did not use it.
  "joints": [{"id", "body", "to", "kind", "angle", "distance", "flip", "gear", "ratio", "at", "dir", "gone"}],   # Only the fields that have a value. gone: the axis does not exist now.
  "measurements": [{"id", "name", "hidden", "of", "value", "bodies", "distance", "angle", "centers", "center_points", "longest", "longest_points", "points", "error"}],   # The fields of measure_between that apply. With "error", "value" is the last correct value.
  "views": [{"name", "data"}],
  "scan": {"file", "unit", "origin"},        # the link to a scan, or an empty Dictionary
  "sculptures": [{"id", "name", "color", "hidden", "how", "replaces", "stamp"}],   # "stamp" is different after each change of the data
  "pictures": [{"sketch", "x", "y", "width", "height", "angle", "strength", "hidden", "stamp", "camera", "sizes"}],
  "show_before": int,                        # the feature of `feature.show_before`, or 0
  "variables": [{"name", "expr", "value"}],
  "sizes": [{"name", "value", "sketch", "constraint"}],   // the reference dimensions with a name
  "features": [{"id", "type", "name", "suppressed", "error", ...the fields above}],
                                             # A fillet or a chamfer has "edge_count", not "edges".
                                             # A shell has "face_count", not "faces".
                                             # A sketch has "plane", "offset" or "cap".
  "bodies": [int],
  "sketches": {"<id>": {
      "origin": [x,y,z], "xdir": [x,y,z], "normal": [x,y,z],
      "dof": int,                            # 0 = fully constrained
      "closed": bool,                        # The sketch can make a solid. During a `live` drag, this is the value from before the drag.
      "conflicts": [int], "redundant": [int],
      "geos": [{"id", "type": "point|line|circle|arc|spline|ellipse", "construction", "free",   # free: the geometry can move
                "radius",               # only for a circle or an arc
                "model",                # true: a copy of an edge or a corner of a solid
                "line": PackedVector2Array,   # polyline for display
                "text", "outline",      # only for a text: the words, and an Array of PackedVector2Array, one closed polyline for each contour
                "points": [{"pos": int, "p": [x,y]}]}],
      "constraints": [{"id", "type", "a", "b", "c", "expr", "value"}]
  }}
}
```

## Text and colors of panels

These rules apply to all panels in the headset, also to the panels of the scan mode and the sculpt mode.

- Text must have 16 points or more (`SMALL` in `app/vr/panel.gd`). One metre has 2000 points, so 16 points are 8 mm. At 0.5 m, this is approximately 0.9 degrees, or 18 pixels of a Quest 2.
- Instructions must have 22 points or more.
- `put()` makes a text smaller if it is too wide. This is for names from the user. For our own names, make the space larger or the name shorter. For a row of buttons with icons, use `row()`.
- The contrast between a text and its background must be 4.5 to 1 or more. This is the value of WCAG 2.2, level AA. Use the colors in `app/vr/util.gd`. `C_DIM` and `C_BAD` are only for `C_PANEL` and `C_KEY`, not for the green and blue buttons.
- An item that is not available can have less contrast.

`text_sizes()` in `app/vr/test/run_tests.gd` examines the hand panel and the colors. The values are from calculations. No person has examined them in a headset.

## Position of the user

The user can sit, stand or lie down, and needs only the space for the hands. This is a requirement. Each panel, tool and mode must obey these rules:

- The Y axis of the scene is the direction to the top of the head, not the vertical direction of the real room. `come_in_front()` in `vr_root.gd` turns the full room (`XROrigin3D`). Thus a new tool can use `Vector3.UP`, `ui.head` and `ui.eye()`, and is then also correct in a bed.
- Do not use the floor, the height above the floor or the boundary of the headset. Do not read the position of a tracker directly.
- Use `_place_panel()` for a panel and `view.fit()` or `view.face_plane()` for the model. They know the distance for a user who lies down.
- No step can need a walk, a turn of the body or a long arm. The pointer, the grips and the thumbstick must be sufficient.
- No step can need a second person, a table or the real room. "Real room" is an option.
- The direction "up" of the part is the Z axis of the core. The position of the user does not change it.

## Module interfaces

VR interface: `app/vr/vr_root.tscn`, root script with `func setup(cad: Node, voice: Node) -> void`. `voice` can be null.

Voice: `app/voice/voice_input.tscn`, root script with:

- `func is_available() -> bool`
- `func start_listening(mode: String) -> void`. Modes: `number`, `name`, `command`, `value`, `size`, `shape`.
- `func stop_listening() -> void`
- signal `partial(text: String)`
- signal `result(mode: String, text: String, value: Variant)`. For `number`, `text` is an `expr` text for the core.
- signal `failed(reason: String)`

`app/voice/README.md` has the other functions, for example `set_variables` and `set_commands`.

If the voice module needs a native library, supply the arm64 `.so` files, the `.gdextension` file, the source code and the license.

### Tables of the VR interface

A table belongs to the file that owns its data. This file has one function that gives `[title, rows, buttons at the bottom]`, the list `BUTTONS`, and `press(k, a)` for the buttons. For a new table, add one line to `_tables` in `vr_root.gd`, and add the object to `_owners`. `_show_table()` and `_on_table()` then use them. `fit_check.gd` is the smallest example.

`app/vr/feature_table.gd` has the table of one feature. For a new feature, change only this file:

- `SIZES` gives the names of the sizes, `SIZES_OF` gives a different name for one type of feature, and `_more_sizes()` gives the optional sizes. `usual` in the state gives the value that the core uses for an optional size.
- `feature_rows()` adds the other rows. If there are many, put them in the file of the tool, for example `rows()` in `lid_tool.gd`.
- `BUTTONS` has the first part of the id of each button, and `press()` has its function. The ids are common to all tables.
- `sketch_dims.gd` adds the dimensions of the sketch. A new feature with the field `sketch` gets them automatically.
- If a button opens the number pad, add its id to `CELLS` in `voice_fields.gd`, so that the user can say the number.

### Modes of the VR interface

The app is always in exactly one mode: the part, a sketch, or an added mode such as the scan mode. **The mode that is open gets all inputs.** The wheel, the hand panel, Undo and Redo (X and Y), B and the voice always operate in the same way. Only the tools are different. A new mode must obey these rules, so that the user learns the controls one time:

1. The wheel has 8 items or less. A group has 8 items or less, and there are at most three steps to a tool. Put the usual tools in the first step.
2. The tool that ends the mode is at the bottom of the wheel, directly or in the group there. The hand panel always shows it as a favorite.
3. An item keeps its direction in all later versions. Use `""` for an empty place, and put a new tool in a group.
4. `suggestions()` gives only the tools that fit the present selection, 7 or less. `can()` gives false for a tool that cannot start now. The wheel then shows it dim, with the reason.
5. Each tool has a hint: one sentence with 75 characters or less.
6. B goes back one step. `back()` gives false if there is nothing to stop. The wheel then opens.
7. The trigger draws or selects. A holds the snap or accepts. A push of the thumbstick opens the number pad or completes a step.

`app/vr/pointer_guard.gd` decides if a panel or the mode gets the pointer. While the user holds the trigger or the grip, the mode keeps it. Thus `free` in `update()` stays true if a stroke crosses a panel.

An added mode is one object. Give it to `add_mode()` in `vr_root.gd` one time. `app/cloud/scan_editor.gd`, `app/sculpt/sculpt_editor.gd` and `app/mesh/mesh_editor.gd` are the examples, and `app/vr/test/mock_mode.gd` is the smallest one.

| Name | Description |
|---|---|
| `NAME` | The name in small letters, for example "scan". It is the title of the wheel and the key for the favorites. |
| `LIST` | The tools: id, and then `label`, `icon` and `hint`. Start each id with the name of the mode, for example `scan_clean`. |
| `WHEEL` | The wheel. The form is in `actions.gd`. |
| `END` | The id of the tool that ends the mode. If there are changes that are not saved, this tool tells the user, and it ends the mode at the second push. |
| `ALSO` | Optional: more commands of the app that operate in this mode, for example `["save"]`. |
| `active` | True while the mode is open. |
| `reach` | The length of the pointer in metres. |
| `can(id)`, `action(id)` | Tells if a tool can start. Starts it. |
| `back()`, `next()` | B. A push of the thumbstick. |
| `prompt()`, `suggestions()` | The text and the tools on the hand panel. |
| `phrases()` | The spoken words: words to id. |
| `undo()`, `redo()`, `can_undo`, `can_redo` | The changes of the mode. They are not changes of the part. |
| `need(id)` | Optional: the reason why a tool is dim. Without it, the text comes from `hints.gd`. |
| `hint()` | Optional: the text on the hand panel if there are no tools to show. |
| `labels(a)` | Optional: the texts at the buttons of the first controller, for example `["Trigger: cut"]`. Start each text with `Trigger`, `Thumbstick`, `Grip` or `a`, the name of the lower button. Without it, the texts are those of the part. |
| `viewing` | Optional: true while the mode only shows a result. The mode then gets the trigger and B, but the wheel has the tools of the part. |
| `bounds()` | The size of the data, for "Fit view". |
| `number_field()` | Optional: the function that opens the number pad for the number that the user can change now, or an invalid `Callable`. A spoken number without a tool uses it (`app/vr/voice_fields.gd`). |
| `update(main, free, dt)` | Each frame. `free` is false while the user points to a panel or uses the wheel. |

The commands in `IN_MODES` (`vr_root.gd`), for example "Files" and "Fit view", operate in each mode. `added_mode()` gives the open added mode or null, `_mode()` also gives a mode with `viewing`, `mode_name()` gives its name, and `editor()` gives the object that gets the tools now.
