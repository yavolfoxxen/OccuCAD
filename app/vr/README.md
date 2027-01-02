# VR interface

This folder contains the interface of OccuCAD in the headset: controllers, wheels, panels, sketch tools and part tools.
The start scene adds `vr_root.tscn` and calls `setup(cad, voice)`. The interface calls the CAD core with the commands in `docs/INTERFACE.md`.

## Controls

The first hand draws. The second hand holds the model. The first hand is the right hand, unless you change it in the help panel.

| Control | Function |
|---|---|
| Trigger | Set a point. Select. Push a key on a panel. |
| A, short push | In a sketch: shows or hides the geometry of the model (`model_lines.gd`). |
| A, hold | In a sketch: snap. Thumbstick left or right: next snap point. Thumbstick up or down: all, point, tangent, line, scan (if a scan is visible), grid. The thumbstick of the second hand does the same. In a pad or a pocket: the shape stops at the flat face below the pointer. |
| A, push | In the part: continue to the next step, for example after the selection of edges. Without a tool: start the last tool again. |
| B, push | Go back one step. During a pull in a sketch: put the elements back. If there is nothing to stop, the wheel opens and stays. |
| B, hold | Open the wheel. Move the hand to an item. Release B. |
| Thumbstick, push in | Type the size of the shape. Complete a spline. In a sketch without a tool: start the last tool again. |
| Thumbstick left or right | Change the type of tool, for example centre circle or 3-point circle. In a chain of lines: the next part is a tangent arc, or a line again. |
| Grip, hold | Slow, accurate pointer (5 to 1) |
| Second hand: grip | Move and turn the model. In a locked view, move only in the sketch plane. |
| Two grips | Change the size of the model |
| Second hand: thumbstick | Up or down: size. Left or right: turn by 15 degrees. In a locked sketch: lock the direction (free, horizontal, vertical). |
| Second hand: thumbstick, push in | Lock or unlock the view |
| Second hand: X and Y | Undo and redo |
| Second hand: thumb on the flat pad beside the buttons | Hides the hand panel and the view cube. They come back when the thumb goes away. |
| Second hand: trigger, hold | Speak a value or a command |
| Menu button | Help |

## How it operates

- **Locked view.** The sketch plane turns to the user and stays in the room. It does not follow the head, because that can make the user feel sick.
- **Snap.** The core gives the snap points. This folder adds horizontal, vertical and all tangent points of the circle below the pointer. When the user selects a snap with the thumbstick, a small movement of the hand does not change it. Each used snap makes a constraint.
- **Wheel.** An item always has the same direction, so the hand learns it. A fast flick is sufficient. Move farther to open a sub-wheel. If a group in a group has the name of its first tool, for example "Pad", a flick starts this tool. The variants are farther.
- **Hand panel.** It shows the next step, the commands that fit the selection, and the row "My tools" (`my_tools.gd`) with the favorites and the last used tools. A tool keeps its place in the row.
- **Hints.** `hints.gd` has one sentence for each tool, and the reason why a tool is dim. `advice.gd` adds the next step to the errors of the core. `toast(text, true)` uses it automatically.
- **Modes.** The part, a sketch and each added mode use the same controls. [INTERFACE.md](../../docs/INTERFACE.md#modes-of-the-vr-interface) has the rules.
- **History.** Push the size of a feature to see all its sizes and options, for example the height of a box, or "Through all". The same table can copy only this feature with a mirror or a pattern.
- **Sketch at distance.** This tool makes a sketch parallel to a base plane. The history can change the distance.
- **Guides.** While the user draws a line, the interface shows horizontal, vertical, parallel and perpendicular guides. It also highlights the reference line.
- **Open ends.** `open_ends()` in `sketch_view.gd` finds the ends that no other end touches, from the points in the state. `gaps()` gives the pairs with a distance of less than 5% of the sketch. `open_text()` gives no message for one open line with its ends far apart, because that can be a path.
- **Colors.** Blue sketch lines can move. Green sketch lines cannot move. Red constraints are in conflict.
- **Model edges.** The tool "Model edges" copies an edge of the solid into the sketch as a guide line, or a corner as a point.
- **Holes.** Draw points or circles in a sketch. Then select "Hole". On a flat face, no sketch is necessary: thumbstick left or right selects one hole, a hole at each corner, or holes on a circle. During the last step, thumbstick left or right: depth or through all. Thumbstick up or down: plain, counterbore or countersink. The head sizes follow the diameter: 1.8 times for a counterbore and 2 times for a countersink.
- **Messages.** The hand panel shows the next step. The text in the room shows only short messages.
- **Licenses.** The help panel shows the notice and all files from `app/licenses/`.
- **Optional number pad.** `ui.offer()` opens the pad at the side after a shape. It does not stop the other tools, and the next pull of the trigger closes it. `ui.ask()` opens a pad that stops the other tools. A spoken variable also uses an optional pad, so the user can examine it.
- **Preview of a value.** `ui.ask_live()` opens a number pad for a value that the model shows before OK. It opens a group, sends the command with `live`, and closes the group. Cancel uses one undo. Use it for a size of a finished feature and for a variable.
- **Edges of a finished feature.** `change_elements()` in `part_editor.gd` sends `feature.show_before`. While `changing()` is true, the core refuses other changes, and `load_bodies()` keeps the picks. When the state has `show_before` = 0, `load_state()` stops the tool. A path of edges uses `want()` = `path` with `picks`: `_add_path()` adds the smooth edges, and `_new_path()` changes a finished feature.
- **Scan mode.** `scan` in `vr_root.gd` is `res://cloud/scan_editor.gd`. It is an added mode. `IN_MODES` has the commands of the app that also operate. If the library is not in the app, `scan.extensions` is empty and the Files panel shows no scans.
- **Sculpt mode.** `clay` in `vr_root.gd` is `res://sculpt/sculpt_editor.gd`. It is also an added mode. `_mode()` also gives it while `clay.viewing` is true, but `added_mode()` does not. `clay.viewing` is true while the user sees the final part. `clay.replaced` has the solids that are hidden, because a visible sculpture is a copy of them. `ALSO` has more commands of the app that also operate.
- **Mesh mode.** `mesh` in `vr_root.gd` is `res://mesh/mesh_editor.gd`. It is also an added mode. X and Y are undo and redo of the part, because a mesh is a feature. `load_state()` reads the mesh again if `mesh_id` is different. `ALSO` has more commands of the app that also operate. `_ask_mesh()` opens the table "Mesh".
- **Exact points.** `_snap_point()` in `part_pick.gd` finds a corner, the middle of an edge or a centre in 0.015 radians of the ray. The last flat face stays in `_spots`, so the centre of a hole is available when the ray goes into the hole. `_ghost` shows the lines of a solid at its new position.
- **Items behind.** `_go_behind()` in `part_pick.gd` keeps the element of the thumbstick in `_deep` until the pointer moves 2 degrees away from it. The highlight shows through the solid.
- **Feature of a face.** `selected_feature()` in `part_editor.gd` gives the feature that made the selected face or edge. A change of the solid clears the selection.
- **Import.** `_import()` in `exchange.gd` sends `save_needed`, and the start scene saves the part. `importing` contains the id of the import until the worker is ready. The start scene does not save in that time, because the file can stop the app. `_is_mesh()` reads the start of a PLY file: a file without triangles is a scan.
- **Operation.** `op` in `part_editor.gd` is `new`, `add` or `cut`. A box, a cylinder or a cone that cuts from a top face gets the core field `down`. It then goes from its position in the direction of -Z, and a new height changes the depth.
- **Level model.** After a free movement, an axis that is less than 8 degrees from the vertical becomes vertical.
- **Sizes.** Each size is an expression, such as `width/2 + 3`. The number pad has buttons for the variables.
- **Angles.** The solver uses the directions of the lines. The user sees the angle at the intersection. If they are different, the interface sends `180 - (value)`. See `angle_command`.
- **Repeat.** `_last` in `vr_root.gd` contains the last tool of the part and of the sketch. `_repeats()` finds the push of the button. The editors do not get that push.
- **Variable from a measurement.** `measured()` in `part_measure.gd` gives the name and the value. The variable contains a number, not a link to the solid.
- **Section view.** `section.gd` keeps the planes in the model. `section_shape.gd` and the shader have the same rule for the types. While it is on, the solids use a shader that removes the pixels in front of the planes. If the first visible surface is the back of a face, the ray came through the cut surface, so the shader makes it orange. `_find_body()` examines only the visible parts of the ray.
- **Magnifier.** `magnifier.gd` draws the meshes of the model again. The shader makes them larger around the pointer and keeps only a round field. It uses no second camera, so each eye gets the correct picture. While it is on, the headset draws the model two times.
- **Files.** The Files panel saves `.vrcad` files, and reads and writes the files of other programs, in `files_dir`. [INTERFACE.md](../../docs/INTERFACE.md) has the list of types. `main.gd` sets this folder on the headset.
- **File names.** `part_name()` gives the name of the current part, and the start scene keeps it with the automatic file. `_switches` has one record for each "open" and "new part", so Undo and Redo of these steps also change the name. `_signature()` compares the parts. If the name is not certain (`_sure`), the app asks before it replaces a file. `message()` shows a text with buttons.
- **List of files.** `_files()` in `part_files.gd` gives the rows of the Files panel: name, path, type and time. `picture.gd` makes a picture after each Save, in the subfolder `pictures`. `_dirty` tells if the part has changes that are not in its file. If a new command does not change the part, add it to `NO_CHANGE`.
- **Lesson.** `lesson.gd` finds the current step from the part and the tools. It keeps no position, so Undo and other tools cannot stop it. `tools` contains the tools that get a frame on the wheel and on the hand panel.
- **More lessons.** `lessons.gd` has the list, the objects at the start and the steps of the other lessons. To add a lesson, add a row to `LIST`, the objects to `prepare()` and a function to `find()`. `l.did` keeps only what the part does not show. Then add its simulated hands to `short_lessons()` in `run_core_test.gd`.
- **Rows of buttons.** `row()` in `panel.gd` puts names on two lines and gives a long name a wider button, so that the text does not become too small. The rules are in [INTERFACE.md](../../docs/INTERFACE.md).
- **In bed and in a small space.** `posture.gd` calculates the position of `XROrigin3D` from the head, so that the view is the front and the top of the head is up. `come_in_front()` in `vr_root.gd` uses it, and then moves the model and the panels. `_follow_posture()` does this at the start, after a reset of the view by the headset, and after a long push of the menu button.
- **View cube.** `view_cube.gd` has the functions `hit`, `point` and `press`, the same as a panel. `turn_for()` calculates the direction of the model.
- **Marked feature.** `marked` in `part_editor.gd` is the feature of the row below the pointer. `_faces_of()` in `part_draw.gd` asks the core one time for each face, and keeps the result until the solid changes.
- **Look of a solid.** `look()` in `part_display.gd` reads `solids` from the state: name, color, `hidden` and `print_face`. `_paint()` gives each color its own material. `bodies[id]["solid"]` is false for a hidden solid, so all functions of the pointer ignore it. `full` is true if the solid has a mesh.
- **Files from the network.** The folder `app/net/` has the upload page, the saved servers and their tables. See `docs/NETWORK.md`. `tests/upload_test.gd` tests the headset as a server, and `tests/servers_test.gd` tests the saved servers.
- **Files without a cable.** `transfer.gd` copies files to and from the folder Download in a different thread. Android 11 or later lets the app write its own files there without a permission. To read a file of a different app, `pick()` opens the file selector of Android through Godot, and the answer is a `content://` address. On a Quest, the answer can be late or not there, so `resumed()` starts a time limit. In the tests, `folder` is a normal folder and `show_selector` is a false selector.
- **Text.** `letters.gd` gets the contours from the font of Godot and gives the core lines and quadratic curves. A text is a line (the base line) with `outline` in the state. The height of the letters is a `distance` on the base line: `(height)*ratio`. `formula()` in `sketch_view.gd` separates the height from the ratio, and does the same for the angle between two lines.
- **Empty places on a wheel.** `""` in a wheel is an empty place, and the nearest item uses it. Thus a new item does not change the directions of the other items.
- **Variable from the number pad.** `unknown()` in `keypad.gd` finds names that do not exist. `keep()` and `open_again()` let a second question use the same pad.
- **Voice.** The user holds the trigger of the second hand. "Speak now." comes when the microphone is ready, and a bar shows the volume. If voice does not work, the user sees the reason. A spoken tool name calls `action(id)`, the same as the wheel. The words are in `actions.gd`. Longer phrases are more reliable than short words.
- **Spoken numbers.** `voice_fields.gd` finds the number that the user can change now: the cell of a table below the pointer, or `number_field()` of the editor. It does this when the user starts to speak, because the pointer can move. The number opens the number pad, and "okay" accepts it. If you add a cell that opens the number pad, add its id to `CELLS`. If a tool opens the number pad in `next()`, add it to `number_field()`.

## Files

| File | Contents |
|---|---|
| `vr_root.gd` | Input, panels, voice, prompts. It calls the editors in each frame. |
| `hand.gd` | State of one controller, filter for hand vibration |
| `trigger_move.gd` | Measures the movement of the pointer when the user pulls the trigger in a sketch |
| `slow_hand.gd` | The slow pointer while the grip is held, for clay, meshes and scans |
| `pointer_guard.gd` | Decides if a panel or the tool gets the pointer |
| `steady_pull.gd` | The trigger uses the pointer from the start of the pull |
| `controller_check.gd` | Tells why the app gets no position of a controller, in a text and in the log |
| `posture.gd` | Sit, stand or lie down: the position of the room around the user |
| `view_control.gd` | Position, turn and size of the model. Locked view. |
| `sketch_editor.gd` | Snap, sketch tools, selection, constraints |
| `solid_sizes.gd` | The sizes that the user says for a tool for solids, or for a finished feature. A new step with a number needs a word in `WORDS`, and a new size of a feature needs a word in `FIELDS`. |
| `sketch_sizes.gd` | The sizes that the user says while a shape is in progress. A new drawing tool needs an entry in `SIZES`. |
| `letters.gd` | The shapes of the letters for the tool "Text" |
| `../photo/photo_tools.gd` | Measures in these pictures: ruler, perspective, edges, second plane, and the table "Picture" |
| `../photo/photo_part.gd` | The outline and the holes of one part in a picture, with corners that the user can move |
| `../photo/photo_straight.gd` | The constraints for this outline: straight lines and equal holes |
| `../photo/photo_dims.gd` | The real sizes of the photo as dimensions of the copied curves |
| `../photo/photo_sizes.gd` | Sizes in a picture, and the scale from real sizes |
| `sketch_picture.gd` | Pictures on the planes of the sketches: reads the file, and shows the picture |
| `sketch_view.gd` | Display of one sketch, its constraints and its dimensions |
| `part_display.gd` | How the user sees the solids: colors, edges, hidden solids, section |
| `part_pick.gd` | Finds the element of the part on the line of the pointer |
| `part_draw.gd` | Draws the preview of the open tool and the selected elements |
| `part_tools.gd` | The steps, instructions, questions and option names of the tools for solids |
| `part_areas.gd` | Selects some shapes of a sketch for a tool |
| `place_tool.gd` | "Put on solid": pairs of elements on two solids |
| `part_measure.gd` | Sizes of the selected element, distance between two elements |
| `part_steps.gd` | Steps of the open tool: start, selected element, next step |
| `copies_tool.gd` | "Leave out copies": the copies of a pattern that the user can remove. Rows for the second direction |
| `copy_sources.gd` | The features that a mirror or a pattern can copy, also a different pattern. Row for the axis or plane of a mirror, a pattern or a split |
| `part_sizes.gd` | Questions of a tool that are more than one number |
| `part_commands.gd` | Command for the core at the end of a tool |
| `part_offers.gd` | Possible tools, tools on the hand panel |
| `part_prompt.gd` | Instruction for the step that is in work |
| `part_editor.gd` | Selection, open tool, actions, Undo, each frame |
| `actions.gd` | All commands: name, icon, wheels, spoken words |
| `voice_commands.gd` | What the app does with the spoken words: it starts a tool, or it puts a number or a name in a field. Other files call `ui.voice_command()` |
| `voice_training.gd` | The voice training: its words, its panel, and the rules for a learned text |
| `voice_guess.gd` | "Did you mean...?": finds the tools with the nearest meaning for words that the app refused. It uses `voice.near` from the voice library, and it compares the words if the model does not know the tools. |
| `voice_fields.gd` | Finds the number that a spoken number changes |
| `hints.gd`, `advice.gd` | One sentence for each tool, what a dim tool needs, and what to do after an error |
| `my_tools.gd` | The favorites and the last used tools of each mode |
| `panel.gd` | Base of all panels. It draws to a texture only after a change. |
| `solid_tool.gd` | Base of a tool for solids that has its own file |
| `bolt_tool.gd` | "Bolt and nut": questions, command, nut that fits |
| `fill_tool.gd` | The last step of "Fill with pattern": the shapes on the face, and their type |
| `hole_places.gd` | The positions of "Hole", "Screw post" and "Screw connection" on a flat face: one, at each corner, or on a circle |
| `next_hole.gd` | The hole for the thread in the solid below a screw hole |
| `measure_tool.gd` | "Measure": distances and angles between points, edges and faces. `part_measure.gd` has the sizes of the selection |
| `complete_sketch.gd` | "Complete sketch": shows the new constraints and sizes, and keeps or removes them |
| `size_table.gd` | "All sizes": the table with the sizes of the open sketch |
| `free_pull.gd` | "Free pull": the sizes that change during a pull |
| `guide_tool.gd` | "Middle line", "Line across curve" and "Equal points" |
| `touch_tool.gd` | "Tangent circle", "Tangent arc" and "Tangent line" |
| `constrain_all.gd` | One constraint for all selected elements, and the marks of the constraints that are there |
| `dimension_types.gd` | The types of a dimension: from the centre or the edge of a circle, the sizes of an arc, the diameter to an axis |
| `snap_types.gd` | "Snap types": a switch for each type of snap |
| `model_lines.gd` | "Model geometry": shows the edges of the solids in a sketch, for selection |
| `same_hole.gd` | "Same hole": more holes with the sizes of an earlier one |
| `pipe_tool.gd` | The points of a pipe in space, for "Pipe" and "Change points" |
| `pull_handle.gd` | The arrow on a finished feature or on a face (`face.handle`). It sends the next size only when the solid of the last size is ready. |
| `hand_labels.gd` | The texts at the buttons of the controllers. They tell the function of each button at this time. Each line starts with the name of its button. If you change a control, also change this file. An added mode gives its lines with `labels(a)`. |
| `controller_model.gd`, `controllers/` | The models of the Quest 2 controllers. The buttons move, and the touched button has a different color. |
| `wheel.gd`, `keypad.gd`, `table.gd`, `hand_panel.gd`, `help_panel.gd` | The panels |
| `section.gd`, `magnifier.gd` | Section view (also "Cut at sketch") and magnifier |
| `kept_measures.gd` | The measurements that stay in the part: lines, texts and table |
| `named_views.gd` | The views with a name |
| `surface_check.gd`, `surface.gdshaderinc` | "Examine surface": stripes, curvature and angle. The clay uses the same shader code |
| `section_shape.gd` | The types of the section view: one plane, a corner, a box |
| `weight.gd` | The materials, the weight, and the mark at the centre of gravity |
| `fit_check.gd` | "Examine fit": the colors and the list of overlaps and small gaps |
| `pins.gd` | "Pins": the cut face of a divided solid, and the places of the pins. Also the places of the screws of a lid |
| `part_files.gd` | The files of the parts and the scans, the Files panel, and the name of the open part. `vr_root.gd` keeps `part_name()`, `restored()` and `recover()` for the start scene |
| `module_links.gd` | The links between the part and the modes for meshes, sculptures and scans: it starts these modes and operates their rows in the history |
| `questions.gd` | The number pad, the letter pad, the messages with buttons, and the table of the variables. Other files call `ui.ask()`, `ui.ask_text()`, `ui.ask_live()`, `ui.offer()` and `ui.message()` |
| `exchange.gd` | Import and export, pictures, saved parts in a part, and the folder Download. `vr_root.gd` keeps `importing` for the start scene |
| `error_watch.gd` | The features with an error: the message, and the red button of the hand panel. |
| `part_variants.gd` | The next free name for "Save as", and the variables of a saved part. |
| `center_shapes.gd` | "Centre on face": moves selected shapes of a sketch to the middle of the face. |
| `repeat.gd` | Repeats a function while its button is held: Undo and Redo. |
| `older_files.gd` | Older versions of saved parts, and deleted parts |
| `quarter_turn.gd` | A turn of 90 degrees in the table of a moved solid, a copy or an import |
| `real_size.gd` | The size of a solid in the table of its scale or its import: a real size gives the factor. |
| `sketch_dims.gd` | The dimensions of a sketch in the table of its feature. |
| `feature_table.gd` | The table of one feature: its sizes, options and buttons. Also the screw sizes. |
| `solid_table.gd` | The tables of the solids: names, colors, materials and weight |
| `history_table.gd` | The history: the sequence of the features, and the place for new features |
| `grid_box_tool.gd` | "Grid box": its questions, its command and its rows in the table |
| `gear_tool.gd` | "Clone", "Add a gear", "Add a rack", "Add a worm" and "Add the second gear" (bevel): a second gear that turns with a first gear |
| `screw_tool.gd` | "Screw connection": the command and its rows in the table |
| `post_tool.gd` | "Screw post": the height, the screw, the command and its rows in the table |
| `datum_tool.gd` | "Construction plane", "axis" and "point": the selection, the results, the values and the rows in the table |
| `datum_view.gd` | Shows the construction objects, and finds the one below the pointer |
| `hinge_tool.gd` | "Printed hinge": the command and its row in the table |
| `wrap_tool.gd` | "Wrap": the height, and the face of a sketch that already touches it |
| `surface_choice.gd` | "Raised" or "Cut" for "Wrap" and "Fill with pattern" |
| `lid_tool.gd` | The rows of a lid with screws in the table, and the next type after a push |
| `plate_editor.gd` | "Print plate", an added mode: the plate of the printer, the places of the solids, and what does not fit |
| `apart_editor.gd` | "Apart", an added mode: the solids move apart, only in the view |
| `apart_ways.gd` | The direction and the distance of each solid for "Apart", from the joints, the pins and the contacts |
| `joint_editor.gd` | "Joint", an added mode: hinges and slides, the movement with the hand, and the red parts |
| `joint_mover.gd` | "Play" and "Stop at contact" for a joint. It tries a position before the user sees it |
| `../strength/strength_tool.gd` | "Strength": the held faces, the forces, the colors and the table |
| `thin_walls.gd` | "Find thin walls": the colors and the list of the smallest walls |
| `supports.gd` | The colors of the faces that need support on a 3D printer |
| `room.gd` | The real room behind the model (passthrough) |
| `lesson.gd` | The panel of the lessons, and the lesson for the first part |
| `lesson_skip.gd` | "Skip": the app does a step of a lesson |
| `lessons.gd` | The list of the lessons, and the steps of the other lessons |
| `view_cube.gd` | Small cube for the standard views |
| `picture.gd` | Picture of a part for the Files panel |
| `slow_save.gd` | "Save" in a different thread, for a part with a sculpture or a picture |
| `shaders.gd` | Shader code for the section view and the magnifier. `warm()` compiles it, and the other special materials, at the start. |
| `frame_times.gd` | The display of the frame times |
| `transfer.gd` | Files from and to the folder Download |
| `util.gd` | Geometry and line drawing |

To add a tool: add it to `LIST` and to a wheel in `actions.gd`, and add its sentence to `hints.gd`. Then add its steps to `DRAW` or `FITS` in `sketch_editor.gd`, or to `STEPS` in `part_tools.gd`.

If a tool for solids needs more than usual steps, give it its own file:

1. Extend `solid_tool.gd` and change only the functions that the tool needs. `bolt_tool.gd` is an example.
2. Add its object to `own` in `part_editor.gd`.
3. Run `part_tools_test` with `-- --write`. It adds the new tool to `part_tools.json`.

## Tests

The tests move simulated hands. A headset is not necessary. `test/mock_cad.gd` is a small replacement for the core. It does not solve constraints.

```
godot --headless --path app -s res://vr/test/run_tests.gd
xvfb-run godot --path app -s res://vr/test/run_tests.gd -- --shots /tmp/shots
```

`run_extra_test.gd` tests the functions that help the user, for example the repeat of a tool.
`res://sculpt/test/sculpt_editor_test.gd` tests the sculpt mode with the core. Build the sculpt library first. `res://mesh/test/mesh_editor_test.gd` tests the mesh mode with the core. `run_scan_test.gd` tests the scan mode in the full interface. Build the point cloud library first, see [BUILD.md](../../docs/BUILD.md).

`run_bench.gd` measures the time of the usual hand movements. It also uses the real core.

`run_random_test.gd` moves the hand at random in a sketch with the real core. It finds undo groups that stay open and references to elements that are gone. `-- 1 30` starts with number 1 and stops after 30 seconds.

`run_core_test.gd` does the same with the real core. It makes a plate with a hole and a fillet, and it calculates the volumes. The library for Linux must be in `app/bin/`. To run one part of it, put `--only sketch_corners` (the name of a function) after `--`.

The second command also saves pictures. The program gives exit code 1 if a check fails. Also examine the output for `SCRIPT ERROR`.

## Limits

- No person has tested the interface in a headset. The distances, text sizes and filter values are estimates.
- All icons and code in this folder are original work.
