# The `.vrcad` file format

A `.vrcad` file is one JSON object in UTF-8. The code is in `documentToJson` and `documentFromJson` in `core/src/document.cpp`.

The file contains the steps to make the part. It does not contain solids, because the core calculates them again. It contains the clay of each sculpture and the points of each mesh.

## Top level

| Key | Contents |
|---|---|
| `format` | Always `"vrcad"` |
| `version` | The number of the oldest format that can contain the part. See [Versions](#versions). |
| `vars` | Array of `[name, expr]` |
| `features` | Array of features, in the sequence of the history |
| `next` | The id for the next feature |
| `marker` | The last visible feature. This key is not in the file if all features are visible. An old app does not read it, and shows the full part. |
| `scan` | The link to a scan: `file` (a name without a folder), `unit` and `origin` (three numbers). This key is not in the file if there is no link. An old app does not read it, and removes it when it saves the part. |
| `solids` | The look of the solids. The key is the id of the body. Each item can have `name`, `color` (`"#rrggbb"`), `hidden` (`true`), `frame` (`true` for a construction solid), `material` (a name), `density` (in g/cm³) and `print`: the print side, with the face in `sig` and the movement of the body in `t`. This key is not in the file if it is empty. An old app does not read it, and removes it when it saves the part. |
| `plate` | The places on the print plate. The key is the id of a solid or a sculpture. The value is a list with `[x, y, angle]` for each copy: the centre in mm from the front left corner of the plate, and the turn in degrees. An empty list tells that the object is not on the plate. This key is not in the file if there are no places. An old app does not read it, and removes it when it saves the part. |
| `joints` | Array of the joints. Each item has `id`, `body`, `to`, `kind`, `on` (the solid of the axis), `face` (`true` for a face, `false` for an edge), `sig` (the data of this element) and `t` (the movement of the solid `on`). It can have `angle`, `distance`, `flip`, `gear` and `ratio`. See [INTERFACE.md](INTERFACE.md). This key is not in the file if there is no joint. An old app does not read it, and removes it when it saves the part. |
| `measures` | Array of the kept measurements. Each item has `id`, `name`, `of`, `v` (the last value), and the ends `a`, `b` and optionally `c`. It can have `hidden`. An end has `point` (a fixed position), or `body`, `t` (the movement of the solid) and the data of a `corner`, a `face` or an `edge`. With `at` (`middle` or `center`), the end is a point of the edge |
| `views` | Array of the kept views. Each item has `name` and `data`. The core does not read `data` |
| `sculptures` | Array of sculptures. Each item has `id`, `name` and `data`: the clay as Base64 text (see [SCULPTING.md](SCULPTING.md)). It can have `color` (`"#rrggbb"`), `hidden` (`true`), `how` (its function in the final part: `add`, `cut` or `common`) and `replaces` (the bodies that are not in the final part, because the sculpture is a copy of them). `format` is the format of `data`, if it is 2 or more: a sculpture with an empty space or a mask has the format 2, and a very large one has the format 3. The core does not read `data`. This key is not in the file if there is no sculpture. |
| `pictures` | Array of the pictures on the planes of sketches. Each item has `sketch` (the id), `data` (a JPG or WebP file as Base64 text), `at` (center x, center y, width, height in mm, and angle in degrees), `strength` (0.05 to 1), `hidden` (`true`), and optionally `camera` (the position of the camera: x, y and distance, in widths of the picture). `sizes` is the optional list of the measured sizes (see `picture.set` in INTERFACE.md). An older app ignores `camera` and `sizes`, and does not write them. The picture keeps its scale, but the list of sizes is lost, and a second plane does not get the correct scale. This key is not in the file if there is no picture. An old app does not read it, and removes it when it saves the part. |

## Versions

The core writes the highest version that applies, and `1` if none applies. Thus an old app can read each file that it can calculate.

| `version` | The file contains one of these |
|---|---|
| `22` | `to_next`, `to_round`, or a pad or a pocket with `begin`, `begin_sig` or `begin_datum`, also in an inserted part |
| `21` | A sketch with a constraint type from 23 to 25, also in an inserted part. Or a line that is perpendicular to an ellipse or a spline |
| `20` | `screws`, `measures`, or `views`. `screws` also in an inserted part |
| `19` | A sculpture with `format` 4 (paint) |
| `18` | A sketch with a guide line or a guide point of a `datum`. A sketch with a constraint type from 18 to 22. A fillet with `radius2`, a `linear` with `count2`, `both` or `full`, or a pattern with `skip`. Also in an inserted part |
| `17` | A `datum`, a feature or a sketch that uses one, or a solid with `frame` |
| `16` | A `remove`, also in an inserted part |
| `15` | An expression with `floor`, `ceil`, `round`, `min` or `max`, or a `gear` with `mate`, `helix`, `herringbone`, `rack` or `bevel`, or a joint with `gear` where one of the two joints is a `slide`, also in an inserted part |
| `14` | A sketch with `faces`, also in an inserted part. A sculpture with `format` 3 |
| `13` | A `screw_post`, also in an inserted part |
| `12` | A `lid` with `kind` = `clips`, also in an inserted part |
| `11` | A `wrap`, a `hinge`, a `grid_box`, or a `fill` on a round face or with the shape `grip`, also in an inserted part |
| `10` | A `lid` with `kind` = `screws`, also in an inserted part |
| `9` | A `boolean` with `clearance` or `exit`, a `bolt`, a `nut`, a `thread` with `clearance`, a `pipe`, a `fill`, `pins`, a `lid`, an import with `part`, or a sculpture with `format` |
| `8` | A sweep with `path_sigs`, `twist`, `scale_end` or `orientation` |
| `7` | A sculpture, a `mesh`, a pad or a pocket with `taper`, a loft with `more`, a loft to a sketch that has only one point, a chamfer with `radius2` or `angle`, a part of an ellipse, a `scale`, a `gear`, a `point_pattern`, a sketch plane with `mid_sig`, `round`, `across_sig` or `across_sketch`, or a `plane_sig2` |
| `6` | A reference dimension (`ref`), a sketch with `home` or `follows`, a closed spline with `ring`, a `rib`, a pad or a pocket with `thin`, a `remove_faces`, a `move_faces`, a `place`, a `split`, a line where a sketch plane cuts a face, a hole with `nut` or with `fit` = `insert`, or a feature with `length2`, `through2`, `to_sig2`, `gap`, `gap2` or `angle2` |
| `5` | A `copy`, a mirror or a pattern with `op` = `new` or with `sources`, a feature with `areas`, or a `shifted` constraint |
| `4` | A hole with `screw`, a `transform`, a pattern with `axis_sig`, a mirror with `plane_sig`, or a text in `at` |
| `3` | A `path_pattern`, a `draft`, a `helix`, a `thread`, an `import`, a shape with `down`, an inclined sketch plane, a copied corner, a text, `xk`, a `rotated` constraint or a `distance` between two circles |
| `2` | `auto_body`, an ellipse, or a spline that has `ts`, `te`, `w` or a point on it |

## Feature

| Key | Contents |
|---|---|
| `id` | Number. A body has the id of the feature that made it. |
| `type` | A feature type from [INTERFACE.md](INTERFACE.md#feature-commands), or `sketch` |
| `name` | Name for the user |
| `off` | `true` if the user stopped the feature |
| `p` | The fields of the feature. They are the same as in `feature.add`. |
| `sketch` | Only for the type `sketch`. See below. |
| `part` | Only for an `import` of a saved part, in place of `brep`. The saved part in this same format, without `sculptures`, `pictures`, `scan` and `solids`. It can contain imports with `part`, to a maximum of 5 levels. |
| `brep` | Only for the type `import`. The solid as text, in the BREP format of OpenCASCADE. It has the size and the position of the original file, before `scale`, `rx`, `ry`, `rz` and `at`. |
| `mesh` | Only for the type `mesh`. `points` has 3 numbers for each point. `sizes`, `corners` and `sharp` are the same as in [INTERFACE.md](INTERFACE.md#feature-commands). `smooth` and `op` are in `p`. |

`p` can also contain data that the core adds:

| Key in `p` | Contents |
|---|---|
| `edge_sigs` | The edges of a fillet or a chamfer, or the one edge of a `hinge`. `body2` is then the second solid, which the core found. See "Faces and edges" below. |
| `sides` | Only in `now` of a chamfer with `radius2` or `angle`: for each edge, the normal `[x, y, z]` of the first face. For a fillet with `radius2`: the direction from the first radius to the second one |
| `face_sigs` | The open faces of a shell, the faces of a draft, a thread, a `remove_faces` or a `move_faces`, or the one face of a `fill` or a `wrap` |
| `shapes` | Only in `now` of a `fill`: the number of shapes |
| `neutral_sig` | The face that does not change in a draft |
| `plane_sig`, `plane_body` | The flat face of a mirror or a split, and its body |
| `fixed`, `corner_sig` | A `scale`: the point that does not move (`center`, `origin` or `corner`), and the data of the corner. A `scale` has `factor`, or `x`, `y` and `z`. |
| `areas` | The selected areas of the sketch. Each item has `edges` and `at`. `edges` has the ids of the curves around the area: positive if the area is to the left of the curve, negative if it is to the right. `at` is a point in the area. |
| `file` | The name of the file of an import, without the folder |
| `way` | The points of a `pipe`. Each item has `at` (three numbers or expressions), or `body` with `corner` (the data of a corner) or `edge` (a round edge in the format of `edge_sigs`; the point is its center) |
| `set` | Only for an import with `part`: the variables of the saved part that have a different value here. Each value is an expression with the variables of the file that contains the import. |
| `more` | The ids of the third and the subsequent sketches of a loft. The first two are in `sketch` and `sketch2`. A loft can also have `smooth` and `closed` |
| `taper` | The angle of the sides of a pad or a pocket, in degrees |
| `radius2`, `angle`, `flip` | The second size or the angle of a chamfer. With `flip`, the first size is on the other face. For a fillet: `radius2` is the radius at the other end, and `flip` exchanges the ends |
| `count2`, `step2`, `axis2` | The second direction of a `linear`. `axis2_sig` and `axis2_body` are its edge or face. Without these, the direction is at a right angle to the first one |
| `both`, `both2`, `full` | A `linear` with copies on two sides of the source, for each direction. With `full`, `step` and `step2` are the full lengths |
| `skip` | The copies that the user left out, each as `[i, j]`. The source is `[0, 0]` |
| `sources` | The ids of the features that a mirror or a pattern copies, if there is more than one. With one feature, the file has `source` |
| `axis_sig`, `axis_body`, `axis_is_face` | The edge or the round face (`axis_is_face` is `true`) of a pattern, and its body |
| `face_sig`, `face_body` | The face of a sketch, and its body |
| `auto_body` | `true`: the core selects the solid (`body`). See [INTERFACE.md](INTERFACE.md#feature-commands). A file from version 0.3.0 or before does not have it. Then the core uses the last solid. |
| `now` | The newest data of the faces and edges above, with the same keys, and the `body` that the core selected. If a `transform`, a `place` or a `scale` with one factor moved a solid, `t` has the full movement of each body: the 12 numbers of a matrix with 3 rows. `t0` is the movement when the user made the sketch. `cap0` is the plane of the pad when the user made the sketch on its end. If you make a file, do not write it. |
| `to_sig`, `to_body` | A pad or a pocket stops at this face. `to_body` is the body of the face. |
| `to_sig2`, `to_body2` | The same for the second direction |
| `from` | A `datum`: its items. An item is `at`, `datum`, `plane`, `axis`, or `sketch` with `geo` and `pos`. It can also be `body` with `corner`, `edge` or `face`, in the formats of "Faces and edges". `c` is the vector of an edge from its start to its end. |
| `kind`, `along`, `solution`, `move`, `hidden` | The other fields of a `datum`, as in [INTERFACE.md](INTERFACE.md#construction-objects) |
| `datum` | The construction plane of a sketch |
| `axis_datum`, `to_datum`, `to_datum2` | The construction axis of a feature, and the construction planes where a pad or a pocket stops |
| `own_sigs`, `to_sigs` | A `place`: the faces or edges of `body`, and those of `to_body`. Each pair has one item in each Array. |
| `own_faces`, `to_faces`, `flips` | A `place`: one `true` or `false` for each pair. It is `true` for a face, `false` for an edge. `flips` turns a direction around. |
| `frame` | The plane of a sketch on a face: `{"o": origin, "n": normal, "x": X direction}` |
| `points` | A sketch plane through three fixed points |
| `mid_sig`, `mid_body` | The second face of a middle plane, and its body. `plane_sig2` and `plane_body2` are the same for a mirror or a split |
| `round` | true: `face_sig` is a round face, and the plane touches it at `angle`. `frame` then has the axis and the direction for the angle 0 |
| `across_sig`, `across_body`, `chord` | A sketch plane across an edge: the edge, its body, and the vector from the selected end to the other end |
| `across_sketch`, `across` | A sketch plane across a curve of a sketch: the sketch and the id of the curve |
| `across_end` | 1: the start of the edge or the curve. 2: its end |
| `corners`, `corner_body` | A sketch plane through three corners of this body |
| `edge_sig`, `edge_body` | A sketch plane that turns around this edge |
| `start` | The first position of such a plane, in the format of `frame`. The app shows it until the solids are ready. |
| `turn`, `over` | The sketch turned by 90, 180 or 270 degrees about its origin, or turned over |
| `home` | The first plane of a sketch that got a different plane, in the format of `frame`. The later features use the difference to find their faces again. |
| `follows` | The id of the sketch that this copy follows. The file also contains the curves of the copy. |
| `cap`, `cap_end` | The sketch is on an end of the pad `cap`. `cap_end` is `true` for the end in the direction of the normal. |

### Faces and edges

| Key | Contents |
|---|---|
| `i`, `n`, `o` | Number of the item, number of items of the same type in the body, number of edges (for a face) or faces (for an edge) |
| `k` | 1 line, 2 circle, 3 other curve, 11 plane, 12 cylinder, 13 sphere, 14 other surface. 0 or no key: a file from version 0.2.1 or before |
| `m`, `l` | Middle point. Length of an edge, or area of a face |
| `d`, `c`, `r` | Direction or normal, center, radius (for a line or a plane: half of its size) |
| `b` | Position of the middle in the box of the body, from 0 to 1 |

## Sketch

| Key | Contents |
|---|---|
| `geos` | Array of geometry |
| `cons` | Array of constraints |
| `next` | The id for the next geometry or constraint |
| `faces` | Optional: the faces whose edges are all in the sketch. Each item has `b` (the body), `f` (the face in the format of `face_sigs`) and `ids` (the lines). |

### Geometry

| Key | Contents |
|---|---|
| `id` | Number, 1 or more. In a constraint, 0 is no geometry, -1 is the X axis and -2 is the Y axis. |
| `t` | Type. See the table below. |
| `v` | Five numbers. See the table below. Unused numbers are 0. |
| `c` | `true` for a guide line |
| `p` | For a spline: the points `[x, y]`. For a part of an ellipse: its start and its end. |
| `ts`, `te` | Only for a spline, optional: the derivative `[x, y]` at the start and at the end. Without it, the points give the direction. |
| `w` | Only for a spline, optional: for each part between two points, the parameter length divided by the distance of the points. Without it, all values are 1. |
| `ring` | Only for a spline, optional: `true` if the spline is closed. Its first and last points have the same position, and the curve is smooth there. |
| `tx`, `o` | Only for a text, with `t` = 1 (the base line): the words, and the outline of the letters. The drawing of an SVG file also has them, but without words. The format is that of `outline` in [INTERFACE.md](INTERFACE.md#sketch-commands). The file contains the shapes, so a part does not change if a different app version has a different font. |
| `xb`, `xe` | Only for a copied model edge: the body, and the edge in the format of `edge_sigs`. If `xe` is a face (`k` is 10 or more), the geometry is a line where the sketch plane cuts this face. If `xb` is a `datum`, the geometry follows this construction object, and `xe` has no function. |
| `xk` | Only for a copied model edge after a trim: 1 if the start is free, 2 if the end is free, 3 for the two ends. For a line, `p` then has the two ends of the full edge. |
| `xb`, `xc` | Only for a copied corner: the body, and the corner. A corner is `{"a": edge, "b": edge, "p": [x, y, z]}`: two edges that end there, and the last position. |

| `t` | Type | `v` |
|---|---|---|
| 0 | point | x, y |
| 1 | line | x1, y1, x2, y2 |
| 2 | circle | center x, center y, radius |
| 3 | arc | center x, center y, radius, start angle, end angle. Angles are in radians, counterclockwise. |
| 4 | spline | Not used. See `p`. |
| 5 | ellipse | center x, center y, end of the first axis x, y, half of the second axis. A negative value puts the end of the second axis to the right of the first axis. |

### Constraint

| Key | Contents |
|---|---|
| `id` | Number |
| `t` | Type. See the table below. |
| `r` | Six numbers: geometry and position of `a`, `b` and `c`. [INTERFACE.md](INTERFACE.md#the-vrcad-node) has the positions. |
| `e` | The expression of a dimension, or an empty text |
| `v` | The last value |
| `weak` | `true` for a size of "Complete sketch". An old app ignores it. |
| `ref`, `n` | Only for a reference dimension: `true`, and its name (optional). `e` is then empty. The solver ignores the dimension. |

| `t` | Type | `t` | Type |
|---|---|---|---|
| 0 | `coincident` | 8 | `symmetric` |
| 1 | `point_on` | 9 | `distance` |
| 2 | `horizontal` | 10 | `distance_x` |
| 3 | `vertical` | 11 | `distance_y` |
| 4 | `parallel` | 12 | `radius` |
| 5 | `perpendicular`. In `a`, the end of a line is also possible for an ellipse or a spline `b`, from version 21. | 13 | `diameter` |
| 6 | `tangent` | 14 | `angle` |
| 7 | `equal` | 15 | `lock` |
| 16 | `rotated`. `v` is the angle of the copy in degrees. | 17 | `shifted`. `v` is the number of steps from the initial curve. |
| 18 | `gap` | 19 | `far` |
| 20 | `axis_diameter` | 21 | `arc_length` |
| 22 | `arc_angle` | 23 | `even` |
| 24 | `middle_line` | 25 | `along`. `v` is the part of the length of the curve. |

## Rules for changes

1. Do not change the numbers in the `t` tables. Add new types at the end.
2. If an old app cannot read the new file correctly, increase `version`. The app refuses a file with a higher version.
3. The core must continue to read all older versions. Users have files on their headsets.
4. Update this document in the same commit.
